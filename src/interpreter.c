#define _GNU_SOURCE

#include "interpreter.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "web.h"
#endif
#include "value.h"
#include "output.h"

#include <math.h>
#include <limits.h>
#include <stdio.h>

static int runtime_error = 0;

typedef enum
{
    LOOP_CONTROL_NONE,
    LOOP_CONTROL_STOP,
    LOOP_CONTROL_SKIP
} LoopControl;

static LoopControl loop_control = LOOP_CONTROL_NONE;

int interpreter_had_error(void)
{
    return runtime_error;
}

static void set_runtime_error(Expr *expr, const char *message)
{
    if (runtime_error)
        return;

    runtime_error = 1;

    fprintf(
        stderr,
        "Error in line %d:\n%s\n",
        expr ? expr->line : 0,
        message
    );
}

/* Safely convert a numeric set index to a positive int. */
static int set_index_from_number(double number, int *index)
{
    if (!isfinite(number) ||
        number < 1.0 ||
        number > (double)INT_MAX)
    {
        return 0;
    }

    int converted = (int)number;

    if ((double)converted != number)
        return 0;

    *index = converted;
    return 1;
}


#include <stdlib.h>
#include <string.h>

#include <strings.h>

#define MAX_VARIABLES 256

typedef struct
{
    char *name;
    Value value;
    int is_num;
    int scope_depth;
} Variable;

static Variable variables[MAX_VARIABLES];

static void set_variable(
    const char *name,
    Value value,
    int is_num
);


#define MAX_OOP_CLASSES 256

typedef struct RuntimeClass RuntimeClass;

struct RuntimeClass
{
    Statement *declaration;
    ValueObject *shared_values;
};

static RuntimeClass runtime_classes[MAX_OOP_CLASSES];
static int runtime_class_count = 0;

static RuntimeClass *active_class = NULL;
static ValueObject *active_instance = NULL;

static int callable_depth = 0;
static int active_oop_scope_depth = 0;
static int return_active = 0;
static Value callable_return_value = { .type = VALUE_NONE };


#define MAX_FUNCTIONS 256

typedef struct
{
    char *name;

    char **parameters;
    int parameter_count;

    Expr *expression;
} Function;

static Function functions[MAX_FUNCTIONS];
static int function_count = 0;

static Function *find_function(const char *name)
{
    for (int i = 0; i < function_count; i++)
    {
        if (
            strcmp(
                functions[i].name,
                name
            ) == 0
        )
        {
            return &functions[i];
        }
    }

    return NULL;
}

static void set_function(
    const char *name,
    char **parameters,
    int parameter_count,
    Expr *expression
)
{
    Function *existing =
        find_function(name);

    if (existing)
    {
        for (int i = 0; i < existing->parameter_count; i++)
            free(existing->parameters[i]);
        free(existing->parameters);
        existing->parameters = NULL;

        if (parameter_count > 0) {
            existing->parameters = calloc((size_t)parameter_count, sizeof(char *));
            if (!existing->parameters) {
                fprintf(stderr, "LOIS: out of memory\n");
                exit(1);
            }
            for (int i = 0; i < parameter_count; i++)
                existing->parameters[i] = strdup(parameters[i]);
        }

        existing->parameter_count = parameter_count;
        existing->expression = expression;

        return;
    }

    if (function_count >= MAX_FUNCTIONS)
    {
        fprintf(
            stderr,
            "LOIS: too many functions\n"
        );

        exit(1);
    }

    functions[function_count].name =
        strdup(name);

    functions[function_count].parameter_count = parameter_count;
    functions[function_count].parameters = NULL;

    if (parameter_count > 0) {
        functions[function_count].parameters =
            calloc((size_t)parameter_count, sizeof(char *));
        if (!functions[function_count].parameters) {
            fprintf(stderr, "LOIS: out of memory\n");
            exit(1);
        }
        for (int i = 0; i < parameter_count; i++)
            functions[function_count].parameters[i] = strdup(parameters[i]);
    }

    functions[function_count].expression =
        expression;

    function_count++;
}

static void free_functions(void)
{
    for (int i = 0; i < function_count; i++)
    {
        free(functions[i].name);

        for (int j = 0; j < functions[i].parameter_count; j++)
            free(functions[i].parameters[j]);
        free(functions[i].parameters);
        functions[i].parameters = NULL;
    }

    function_count = 0;
}

static int variable_count = 0;

static Variable *find_variable_in_scope(
    const char *name,
    int scope_depth
)
{
    for (int i = variable_count - 1; i >= 0; i--)
    {
        if (
            variables[i].scope_depth == scope_depth &&
            strcmp(variables[i].name, name) == 0
        )
            return &variables[i];
    }

    return NULL;
}

static Variable *find_variable(const char *name)
{
    for (int i = variable_count - 1; i >= 0; i--)
    {
        if (
            variables[i].scope_depth <= active_oop_scope_depth &&
            strcmp(variables[i].name, name) == 0
        )
            return &variables[i];
    }

    return NULL;
}


static RuntimeClass *find_runtime_class(const char *name)
{
    if (!name)
        return NULL;

    for (int i = 0; i < runtime_class_count; i++)
    {
        if (
            runtime_classes[i].declaration &&
            strcasecmp(runtime_classes[i].declaration->name, name) == 0
        )
            return &runtime_classes[i];
    }

    return NULL;
}

static Value *find_shared_attribute(
    RuntimeClass *class_entry,
    const char *name
)
{
    int depth = 0;

    while (class_entry && depth++ < MAX_OOP_CLASSES)
    {
        Value *value = value_object_get(
            class_entry->shared_values,
            name
        );

        if (value)
            return value;

        const char *parent_name =
            class_entry->declaration->parent_class;

        class_entry = parent_name
            ? find_runtime_class(parent_name)
            : NULL;
    }

    return NULL;
}

/*
 * An ordinary local/parameter variable takes precedence.
 * Otherwise, a name can refer to a shared class attribute.
 */
static void assign_named_value(
    const char *name,
    Value *replacement,
    int is_num
)
{
    if (!name || !replacement)
        return;

    Variable *variable = find_variable(name);

    if (variable)
    {
        set_variable(name, *replacement, is_num);
        *replacement = value_none();
        return;
    }

    Value *shared = find_shared_attribute(active_class, name);

    if (shared)
    {
        value_free(shared);
        *shared = *replacement;
        *replacement = value_none();
        return;
    }

    set_variable(name, *replacement, is_num);
    *replacement = value_none();
}


static int lois_is_comparison_operator(TokenType type)
{
    return
        type == TOKEN_GREATER ||
        type == TOKEN_LESS ||
        type == TOKEN_GREATER_EQUAL ||
        type == TOKEN_LESS_EQUAL ||
        type == TOKEN_EQUAL_EQUAL ||
        type == TOKEN_NOT_EQUAL ||
        type == TOKEN_ASSIGN;
}

static int lois_values_equal(const Value *left, const Value *right)
{
    if (
        (left->type == VALUE_NUMBER || left->type == VALUE_BOOL) &&
        (right->type == VALUE_NUMBER || right->type == VALUE_BOOL)
    )
        return left->number == right->number;

    if (left->type != right->type)
        return 0;

    switch (left->type)
    {
        case VALUE_STRING:
            return strcmp(
                left->string ? left->string : "",
                right->string ? right->string : ""
            ) == 0;

        case VALUE_NONE:
            return 1;

        case VALUE_SET:
            if (left->set.count != right->set.count)
                return 0;

            for (int i = 0; i < left->set.count; i++)
            {
                if (!lois_values_equal(
                    &left->set.items[i],
                    &right->set.items[i]
                ))
                    return 0;
            }
            return 1;

        case VALUE_OBJECT:
            return left->object == right->object;

        case VALUE_NUMBER:
        case VALUE_BOOL:
            return left->number == right->number;
    }

    return 0;
}

/* Returns -1 when the comparison is invalid. */
static int lois_compare_values(
    Expr *expr,
    TokenType operator,
    Value *left,
    Value *right
)
{
    if (
        operator == TOKEN_EQUAL_EQUAL ||
        operator == TOKEN_ASSIGN
    )
        return lois_values_equal(left, right);

    if (operator == TOKEN_NOT_EQUAL)
        return !lois_values_equal(left, right);

    int numeric_left =
        left->type == VALUE_NUMBER || left->type == VALUE_BOOL;
    int numeric_right =
        right->type == VALUE_NUMBER || right->type == VALUE_BOOL;

    if (numeric_left && numeric_right)
    {
        double a = left->number;
        double b = right->number;

        switch (operator)
        {
            case TOKEN_GREATER:       return a > b;
            case TOKEN_LESS:          return a < b;
            case TOKEN_GREATER_EQUAL: return a >= b;
            case TOKEN_LESS_EQUAL:    return a <= b;
            default:                  break;
        }
    }

    if (
        left->type == VALUE_STRING &&
        right->type == VALUE_STRING
    )
    {
        int result = strcmp(
            left->string ? left->string : "",
            right->string ? right->string : ""
        );

        switch (operator)
        {
            case TOKEN_GREATER:       return result > 0;
            case TOKEN_LESS:          return result < 0;
            case TOKEN_GREATER_EQUAL: return result >= 0;
            case TOKEN_LESS_EQUAL:    return result <= 0;
            default:                  break;
        }
    }

    set_runtime_error(
        expr,
        "these value types cannot be ordered against each other"
    );
    return -1;
}

static Value evaluate(Expr *expr);
static void execute_statement(Statement *statement);

static Value construct_object(Expr *expr);
static Value evaluate_method_call(Expr *expr);
static int store_object_member(Expr *target, Value *replacement);

static Value execute_oop_callable(
    RuntimeClass *owner,
    char **parameters,
    int parameter_count,
    Statement *body,
    ValueObject *object,
    Value *arguments,
    int argument_count,
    Expr *origin
);

static void invoke_constructor(
    RuntimeClass *class_entry,
    ValueObject *object,
    Value *arguments,
    int argument_count,
    Expr *origin
);

/*
 * Resolve a writable set destination without copying its contents.
 * Supports both set(index) and nested set(index)(index).
 */
static int resolve_set_element(Expr *target, Value **element_out);

static int resolve_set_destination(
    Expr *target,
    Value **container_out,
    int *index_out
)
{
    if (!target || !container_out || !index_out)
        return 0;

    Value *container = NULL;
    Expr *index_expr = NULL;

    if (target->type == EXPR_CALL)
    {
        if (target->call_argument_count != 1 ||
            !target->call_arguments)
            return 0;

        Variable *variable = find_variable(target->call_name);

        if (!variable || variable->value.type != VALUE_SET)
            return 0;

        container = &variable->value;
        index_expr = target->call_arguments[0];
    }
    else if (target->type == EXPR_INDEX)
    {
        Value *parent_element = NULL;

        if (!resolve_set_element(target->left, &parent_element))
            return 0;

        if (!parent_element || parent_element->type != VALUE_SET)
            return 0;

        container = parent_element;
        index_expr = target->right;
    }
    else
    {
        return 0;
    }

    if (!index_expr || container->type != VALUE_SET)
        return 0;

    Value index_value = evaluate(index_expr);

    if (index_value.type != VALUE_NUMBER)
    {
        value_free(&index_value);
        return 0;
    }

    int index = 0;
    int valid = set_index_from_number(index_value.number, &index);
    value_free(&index_value);

    if (!valid)
        return 0;

    if (container->set.count < 0 ||
        container->set.capacity < container->set.count ||
        index > container->set.count + 1)
        return 0;

    *container_out = container;
    *index_out = index;
    return 1;
}

static int resolve_set_element(Expr *target, Value **element_out)
{
    Value *container = NULL;
    int index = 0;

    if (!element_out ||
        !resolve_set_destination(target, &container, &index))
        return 0;

    Value *element = value_set_get(container, index);

    if (!element)
        return 0;

    *element_out = element;
    return 1;
}

static int store_set_destination(
    Expr *target,
    Value *replacement
)
{
    Value *container = NULL;
    int index = 0;

    if (!replacement ||
        !resolve_set_destination(target, &container, &index))
        return 0;

    if (index <= container->set.count)
    {
        Value *existing = value_set_get(container, index);

        if (!existing)
            return 0;

        value_free(existing);
        *existing = *replacement;
        *replacement = value_none();
        return 1;
    }

    if (index == container->set.count + 1)
        return value_set_add(container, replacement);

    return 0;
}

static void set_variable(
    const char *name,
    Value value,
    int is_num
)
{
    Variable *existing =
        find_variable_in_scope(name, active_oop_scope_depth);

    if (!existing && active_oop_scope_depth > 0)
    {
        Variable *visible = find_variable(name);

        if (visible && visible->scope_depth == 0)
            existing = visible;
    }

    if (existing)
    {
        value_free(&existing->value);
        existing->value = value;
        existing->is_num = is_num;
        return;
    }

    if (variable_count >= MAX_VARIABLES)
    {
        fprintf(stderr, "LOIS: too many variables\n");
        exit(1);
    }

    char *name_copy = strdup(name);

    if (!name_copy)
    {
        value_free(&value);
        fprintf(stderr, "LOIS: out of memory while creating variable name\n");
        exit(1);
    }

    variables[variable_count].name = name_copy;
    variables[variable_count].value = value;
    variables[variable_count].is_num = is_num;
    variables[variable_count].scope_depth = active_oop_scope_depth;

    variable_count++;
}

/*
 * Prepare all function parameter values and saved variables
 * before changing the interpreter's variable table.
 */
static void discard_prepared_function_parameters(
    Variable *saved,
    int saved_count,
    Value *parameter_values,
    int parameter_count
)
{
    if (saved)
    {
        for (int i = 0; i < saved_count; i++)
        {
            free(saved[i].name);
            value_free(&saved[i].value);
        }
    }

    if (parameter_values)
    {
        for (int i = 0; i < parameter_count; i++)
            value_free(&parameter_values[i]);
    }

    free(saved);
    free(parameter_values);
}

static int prepare_function_parameters(
    Function *function,
    const Value *arguments,
    Variable **saved_out,
    int *saved_count_out,
    Value **parameter_values_out
)
{
    *saved_out = NULL;
    *saved_count_out = 0;
    *parameter_values_out = NULL;

    int count = function->parameter_count;

    Variable *saved = count
        ? calloc((size_t)count, sizeof(Variable))
        : NULL;

    Value *parameter_values = count
        ? calloc((size_t)count, sizeof(Value))
        : NULL;

    int saved_count = 0;

    if (count && (!saved || !parameter_values))
        goto failure;

    for (int i = 0; i < count; i++)
    {
        Variable *existing =
            find_variable(function->parameters[i]);

        if (existing)
        {
            char *saved_name = strdup(existing->name);

            if (!saved_name)
                goto failure;

            Value saved_value = value_none();

            if (!value_copy_try(&existing->value, &saved_value))
            {
                free(saved_name);
                goto failure;
            }

            saved[saved_count].name = saved_name;
            saved[saved_count].value = saved_value;
            saved[saved_count].is_num = existing->is_num;
            saved_count++;
        }

        if (!value_copy_try(&arguments[i], &parameter_values[i]))
            goto failure;
    }

    *saved_out = saved;
    *saved_count_out = saved_count;
    *parameter_values_out = parameter_values;

    return 1;

failure:
    discard_prepared_function_parameters(
        saved,
        saved_count,
        parameter_values,
        count
    );

    return 0;
}

/* Restore the original variables after temporary parameters are removed. */
static void restore_function_parameters(
    Variable *saved,
    int saved_count
)
{
    for (int i = 0; i < saved_count; i++)
    {
        set_variable(
            saved[i].name,
            saved[i].value,
            saved[i].is_num
        );

        saved[i].value = value_none();
        free(saved[i].name);
        saved[i].name = NULL;
    }
}

static void print_number(double number)
{
    char buffer[64];

    if (number == (long long)number)
    {
        snprintf(
            buffer,
            sizeof(buffer),
            "%lld",
            (long long)number
        );
    }
    else
    {
        snprintf(
            buffer,
            sizeof(buffer),
            "%.12g",
            number
        );
    }

    lois_print(buffer);
}

static void print_value(Value *value)
{

    if (value->type == VALUE_STRING)
    {
        lois_print(value->string);
    }
    else if (value->type == VALUE_NUMBER)
    {
        print_number(value->number);
    }
    else if (value->type == VALUE_BOOL)
    {
        lois_print(
            value->number != 0
                ? "True"
                : "False"
        );
    }
    else if (value->type == VALUE_SET)
    {
        lois_print("{");

        for (int i = 0;
             i < value->set.count;
             i++)
        {
            if (i > 0)
                lois_print(",");

            print_value(
                &value->set.items[i]
            );
        }

        lois_print("}");
    }
    else if (value->type == VALUE_OBJECT)
    {
        if (value->object && value->object->class_name)
            lois_print(value->object->class_name);
        else
            lois_print("object");
    }
}
static int truthy(Value *value)
{
    if (!value)
        return 0;

    switch (value->type)
    {
        case VALUE_NUMBER:
        case VALUE_BOOL:
            return value->number != 0;

        case VALUE_STRING:
            return value->string && value->string[0] != '\0';

        case VALUE_SET:
            return value->set.count > 0;

        case VALUE_OBJECT:
            return value->object != NULL;

        case VALUE_NONE:
        default:
            return 0;
    }
}

static Value evaluate(Expr *expr)
{
    if (!expr)
        return value_none();

    /*
     * Chained comparisons:
     *     1 < age < 18
     *
     * Each operand is evaluated once. Stop at the first
     * false comparison.
     */
    if (expr->type == EXPR_COMPARE_CHAIN)
    {
        if (expr->chain_count < 2)
            return value_bool(1);

        Value previous = evaluate(expr->chain_operands[0]);

        if (previous.type == VALUE_NONE)
            return value_none();

        for (int i = 0; i < expr->chain_count - 1; i++)
        {
            Value next = evaluate(expr->chain_operands[i + 1]);

            if (next.type == VALUE_NONE)
            {
                value_free(&previous);
                return value_none();
            }

            int result = lois_compare_values(
                expr,
                expr->chain_operators[i],
                &previous,
                &next
            );

            value_free(&previous);

            if (result < 0)
            {
                value_free(&next);
                return value_none();
            }

            if (!result)
            {
                value_free(&next);
                return value_bool(0);
            }

            previous = next;
        }

        value_free(&previous);
        return value_bool(1);
    }

    if (expr->type == EXPR_LITERAL)
        return value_string(expr->text);

    /* Set literal.
     *
     * EXPR_SET stores its elements as a linked Expr chain
     * through left or right */
    if (expr->type == EXPR_SET)
    {
        Value set = value_set();

        Expr *element = expr->left;

        while (element)
        {
            Value item =
                evaluate(element);

            if (item.type == VALUE_NONE)
            {
                value_free(&set);
                return value_none();
            }

            if (!value_set_add(&set, &item))
            {
                value_free(&item);
                value_free(&set);
                set_runtime_error(expr, "out of memory while growing set");
                return value_none();
            }

            element = element->right;
        }

        return set;
    }

    if (expr->type == EXPR_NUMBER)
        return value_number(expr->number);

    if (expr->type == EXPR_BOOLEAN)
        return value_bool((int)expr->number);

    if (expr->type == EXPR_VARIABLE)
    {
        Variable *variable = find_variable(expr->text);

        if (variable)
            return value_copy(&variable->value);

        Value *shared = find_shared_attribute(active_class, expr->text);

        if (shared)
            return value_copy(shared);

        char message[256];

        snprintf(
            message,
            sizeof(message),
            "%s is not defined",
            expr->text
        );

        set_runtime_error(expr, message);
        return value_none();
    }

    if (expr->type == EXPR_MEMBER)
    {
        /*
         * Static-style class attribute access:
         *
         *     Character.total_characters
         */
        if (
            expr->left &&
            expr->left->type == EXPR_VARIABLE &&
            !find_variable(expr->left->text)
        )
        {
            RuntimeClass *class_entry =
                find_runtime_class(expr->left->text);

            if (class_entry)
            {
                Value *shared = find_shared_attribute(
                    class_entry,
                    expr->text
                );

                if (!shared)
                {
                    set_runtime_error(expr, "class has no such shared attribute");
                    return value_none();
                }

                return value_copy(shared);
            }
        }

        /*
         * Instance attribute access:
         *
         *     player.health
         *     self.name
         */
        Value receiver = evaluate(expr->left);

        if (receiver.type != VALUE_OBJECT || !receiver.object)
        {
            set_runtime_error(expr, "member access requires an object");
            value_free(&receiver);
            return value_none();
        }

        Value *member = value_object_get(receiver.object, expr->text);

        if (!member)
        {
            set_runtime_error(expr, "object has no such attribute");
            value_free(&receiver);
            return value_none();
        }

        Value result = value_copy(member);
        value_free(&receiver);
        return result;
    }

    /*
     * Conditional expression:
     *
     *     if condition then value else value
     *
     * Only the selected branch is evaluated.
     */
    if (expr->type == EXPR_METHOD_CALL)
        return evaluate_method_call(expr);

    if (expr->type == EXPR_CONDITIONAL)
    {
        Value condition =
            evaluate(expr->condition);

        if (condition.type == VALUE_NONE)
            return value_none();

        int result =
            truthy(&condition);

        value_free(&condition);

        if (result)
            return evaluate(expr->left);

        return evaluate(expr->right);
    }

    /*
     * Index the result of any expression.
     *
     *     nested(1)(2)
     *
     * The left side is evaluated first and must produce
     * a set. Indexing remains 1-based.
     */
    if (expr->type == EXPR_INDEX)
    {
        Value base = evaluate(expr->left);

        if (base.type == VALUE_NONE)
            return value_none();

        if (base.type != VALUE_SET)
        {
            set_runtime_error(
                expr,
                "only sets can be indexed"
            );

            value_free(&base);
            return value_none();
        }

        Value index_value = evaluate(expr->right);

        if (index_value.type != VALUE_NUMBER)
        {
            set_runtime_error(
                expr,
                "set index requires a number"
            );

            value_free(&index_value);
            value_free(&base);
            return value_none();
        }

        int index;

        if (!set_index_from_number(index_value.number, &index))
        {
            set_runtime_error(
                expr,
                "set index must be a positive integer"
            );

            value_free(&index_value);
            value_free(&base);
            return value_none();
        }

        Value *item = value_set_get(&base, index);

        if (!item)
        {
            char message[256];

            snprintf(
                message,
                sizeof(message),
                "set index %d out of range",
                index
            );

            set_runtime_error(expr, message);

            value_free(&index_value);
            value_free(&base);
            return value_none();
        }

        Value result = value_none();

        if (!value_copy_try(item, &result))
        {
            set_runtime_error(
                expr,
                "out of memory while copying indexed set value"
            );
        }

        value_free(&index_value);
        value_free(&base);

        return result;
    }

    if (expr->type == EXPR_CALL)
    {
        RuntimeClass *class_entry =
            find_runtime_class(expr->call_name);

        if (class_entry)
            return construct_object(expr);

        /*
         * First check whether this is a user-defined LOIS
         * function.
         */
        Function *function =
            find_function(expr->call_name);

        if (function)
        {
            if (
                expr->call_argument_count !=
                function->parameter_count
            )
            {
                char message[256];

                snprintf(
                    message,
                    sizeof(message),
                    "function %s expects %d argument(s), got %d",
                    function->name,
                    function->parameter_count,
                    expr->call_argument_count
                );

                set_runtime_error(expr, message);

                return value_none();
            }

            /*
             * Evaluate arguments BEFORE installing
             * the function parameters.
             */
            Value *arguments = expr->call_argument_count
                ? calloc((size_t)expr->call_argument_count, sizeof(Value))
                : NULL;
            if (expr->call_argument_count && !arguments) {
                fprintf(stderr, "LOIS: out of memory\n");
                exit(1);
            }

            for (int i = 0;
                 i < expr->call_argument_count;
                 i++)
            {
                arguments[i] =
                    evaluate(
                        expr->call_arguments[i]
                    );

                if (arguments[i].type == VALUE_NONE)
                {
                    for (int j = 0; j < i; j++)
                        value_free(&arguments[j]);
                    free(arguments);
                    return value_none();
                }
            }

            /*
             * Save variables which have the same names
             * as the function parameters.
             */
            Variable *saved = NULL;
            int saved_count = 0;
            Value *parameter_values = NULL;

            if (!prepare_function_parameters(
                    function,
                    arguments,
                    &saved,
                    &saved_count,
                    &parameter_values))
            {
                set_runtime_error(
                    expr,
                    "out of memory while preparing function parameters"
                );

                for (int i = 0; i < expr->call_argument_count; i++)
                    value_free(&arguments[i]);

                free(arguments);
                return value_none();
            }

            for (int i = 0; i < function->parameter_count; i++)
            {
                set_variable(
                    function->parameters[i],
                    parameter_values[i],
                    arguments[i].type == VALUE_NUMBER
                );

                parameter_values[i] = value_none();
            }

            Value result;

            if (function->expression)
            {
                result =
                    evaluate(
                        function->expression
                    );
            }
            else
            {
                result =
                    value_number(0);
            }

            /*
             * Remove temporary parameters.
             */
            for (int i = 0;
                 i < function->parameter_count;
                 i++)
            {
                Variable *variable =
                    find_variable(
                        function->parameters[i]
                    );

                if (variable)
                {
                    value_free(
                        &variable->value
                    );

                    free(variable->name);

                    int index =
                        (int)(variable - variables);

                    for (int j = index;
                         j < variable_count - 1;
                         j++)
                    {
                        variables[j] =
                            variables[j + 1];
                    }

                    variable_count--;
                }
            }

            restore_function_parameters(saved, saved_count);

            for (int i = 0; i < expr->call_argument_count; i++)
                value_free(&arguments[i]);

            free(arguments);
            free(saved);
            free(parameter_values);
            return result;
        }

        /*
         * Set indexing:
         *
         *     number(1)
         *     number(i)
         *
         * If the call name is a set rather than a function,
         * treat its single argument as a 1-based index.
         */
        Variable *set_variable =
            find_variable(expr->call_name);

        if (set_variable &&
            set_variable->value.type == VALUE_SET)
        {
            if (expr->call_argument_count != 1)
            {
                set_runtime_error(
                    expr,
                    "set indexing expects exactly 1 index"
                );

                return value_none();
            }

            Value index_value =
                evaluate(expr->call_arguments[0]);

            if (index_value.type != VALUE_NUMBER)
            {
                set_runtime_error(
                    expr,
                    "set index requires a number"
                );

                value_free(&index_value);
                return value_none();
            }

            int index;

            if (!set_index_from_number(index_value.number, &index))
            {
                set_runtime_error(
                    expr,
                    "set index must be a positive integer"
                );

                value_free(&index_value);
                return value_none();
            }

            Value *item =
                value_set_get(
                    &set_variable->value,
                    index
                );

            if (!item)
            {
                char message[256];

                snprintf(
                    message,
                    sizeof(message),
                    "set index %d out of range",
                    index
                );

                set_runtime_error(expr, message);

                value_free(&index_value);
                return value_none();
            }

            Value result =
                value_copy(item);

            value_free(&index_value);

            return result;
        }

        /*
         * Otherwise this must be a built-in math function.
         *
         * Built-in math functions currently take exactly
         * one argument.
         */
        if (expr->call_argument_count != 1)
        {
            char message[256];

            snprintf(
                message,
                sizeof(message),
                "math function '%s' expects exactly 1 argument",
                expr->call_name
            );

            set_runtime_error(expr, message);

            return value_none();
        }

        Value argument =
            evaluate(
                expr->call_arguments[0]
            );

        if (argument.type != VALUE_NUMBER)
        {
            char message[256];

            snprintf(
                message,
                sizeof(message),
                "math function '%s' requires a number",
                expr->call_name
            );

            set_runtime_error(expr, message);

            value_free(&argument);
            return value_none();
        }

        double x =
            argument.number;

        double result;

        if (strcasecmp(expr->call_name, "rad") == 0)
        {
            /*
             * Convert degrees to radians.
             * A value already marked as radians stays unchanged.
             */
            result = argument.is_radians
                ? x
                : x * acos(-1.0) / 180.0;

            value_free(&argument);

            Value converted = value_number(result);
            converted.is_radians = 1;
            return converted;
        }
        else if (strcasecmp(expr->call_name, "root") == 0)
        {
            if (x < 0)
            {
                set_runtime_error(
                    expr,
                    "root requires a non-negative number"
                );

                value_free(&argument);
                return value_none();
            }

            result = sqrt(x);
        }
        else if (strcasecmp(expr->call_name, "root3") == 0)
        {
            result = cbrt(x);
        }
        else if (strcasecmp(expr->call_name, "root4") == 0)
        {
            if (x < 0)
            {
                set_runtime_error(
                    expr,
                    "root4 requires a non-negative number"
                );

                value_free(&argument);
                return value_none();
            }

            result = pow(x, 1.0 / 4.0);
        }
        else if (strcasecmp(expr->call_name, "root5") == 0)
        {
            result = pow(x, 1.0 / 5.0);
        }
        else if (strcasecmp(expr->call_name, "sin") == 0)
        {
            double angle = argument.is_radians
                ? x
                : x * acos(-1.0) / 180.0;

            result = sin(angle);
        }
        else if (strcasecmp(expr->call_name, "cos") == 0)
        {
            double angle = argument.is_radians
                ? x
                : x * acos(-1.0) / 180.0;

            result = cos(angle);
        }
        else if (strcasecmp(expr->call_name, "tan") == 0)
        {
            double angle = argument.is_radians
                ? x
                : x * acos(-1.0) / 180.0;

            if (fabs(cos(angle)) < 1e-12)
            {
                set_runtime_error(
                    expr,
                    "tan is undefined at this value"
                );

                value_free(&argument);
                return value_none();
            }

            result = tan(angle);
        }
        else if (strcasecmp(expr->call_name, "log") == 0)
        {
            if (x <= 0)
            {
                set_runtime_error(
                    expr,
                    "log requires a positive number"
                );

                value_free(&argument);
                return value_none();
            }

            result = log10(x);
        }
        else if (strcasecmp(expr->call_name, "ln") == 0)
        {
            if (x <= 0)
            {
                set_runtime_error(
                    expr,
                    "ln requires a positive number"
                );

                value_free(&argument);
                return value_none();
            }

            result = log(x);
        }
        else if (strcasecmp(expr->call_name, "abs") == 0)
        {
            result = fabs(x);
        }
        else if (strcasecmp(expr->call_name, "round") == 0)
        {
            result = round(x);
        }
        else if (strcasecmp(expr->call_name, "floor") == 0)
        {
            result = floor(x);
        }
        else if (strcasecmp(expr->call_name, "ceil") == 0)
        {
            result = ceil(x);
        }
        else
        {
            char message[256];

            snprintf(
                message,
                sizeof(message),
                "unknown function '%s'",
                expr->call_name
            );

            set_runtime_error(expr, message);

            value_free(&argument);
            return value_none();
        }

        value_free(&argument);

        return value_number(result);
    }

    if (expr->type == EXPR_UNARY)
    {
        Value right =
            evaluate(expr->right);

        /*
         * Factorial.
         *
         *     5!  -> 120
         *     0!  -> 1
         *
         * Factorial only accepts non-negative integers.
         */
        if (expr->operator == TOKEN_FACTORIAL)
        {
            if (right.type != VALUE_NUMBER)
            {
                set_runtime_error(
                    expr,
                    "factorial requires a number"
                );

                value_free(&right);
                return value_none();
            }

            double n = right.number;

            if (n < 0 || floor(n) != n)
            {
                set_runtime_error(
                    expr,
                    "factorial requires a non-negative integer"
                );

                value_free(&right);
                return value_none();
            }

            double result = 1;

            for (double i = 2; i <= n; i++)
                result *= i;

            value_free(&right);

            return value_number(result);
        }

        if (expr->operator == TOKEN_MINUS)
        {
            if (right.type != VALUE_NUMBER)
            {
                value_free(&right);
                return value_none();
            }

            double result =
                -right.number;

            value_free(&right);

            return value_number(result);
        }

        /*
         * Unary Boolean NOT.
         */
        if (expr->operator == TOKEN_NOT)
        {
            int result =
                truthy(&right) ? 0 : 1;

            value_free(&right);

            return value_bool(result);
        }

        value_free(&right);

        return value_none();
    }

    if (expr->type == EXPR_BINARY)
    {
        /*
         * Python-style logical operators:
         *
         *     left and right  -> left if left is falsey, else right
         *     left or right   -> left if left is truthy, else right
         *
         * The unused operand is never evaluated. The selected Value
         * is returned directly, preserving its original type.
         */
        if (
            expr->operator == TOKEN_AND ||
            expr->operator == TOKEN_OR
        )
        {
            Value left = evaluate(expr->left);

            if (runtime_error)
                return left;

            int left_true = truthy(&left);

            if (
                expr->operator == TOKEN_AND &&
                !left_true
            )
                return left;

            if (
                expr->operator == TOKEN_OR &&
                left_true
            )
                return left;

            value_free(&left);
            return evaluate(expr->right);
        }

        Value left =
            evaluate(expr->left);

        if (left.type == VALUE_NONE)
            return value_none();

        Value right =
            evaluate(expr->right);

        if (right.type == VALUE_NONE)
        {
            value_free(&left);
            return value_none();
        }

                if (lois_is_comparison_operator(expr->operator))
        {
            int result = lois_compare_values(
                expr,
                expr->operator,
                &left,
                &right
            );

            value_free(&left);
            value_free(&right);

            if (result < 0)
                return value_none();

            return value_bool(result);
        }

        /*
         * String concatenation.
         *
         * Adjacent output pieces use + internally.
         * Allocate the complete result dynamically instead of
         * silently truncating long strings in fixed-size buffers.
         */
        if (
            expr->operator == TOKEN_PLUS &&
            (
                left.type == VALUE_STRING ||
                right.type == VALUE_STRING
            )
        )
        {
            char left_number[64];
            char right_number[64];

            const char *left_text;
            const char *right_text;

            if (left.type == VALUE_STRING)
            {
                left_text = left.string ? left.string : "";
            }
            else
            {
                snprintf(
                    left_number,
                    sizeof(left_number),
                    "%.12g",
                    left.number
                );
                left_text = left_number;
            }

            if (right.type == VALUE_STRING)
            {
                right_text = right.string ? right.string : "";
            }
            else
            {
                snprintf(
                    right_number,
                    sizeof(right_number),
                    "%.12g",
                    right.number
                );
                right_text = right_number;
            }

            size_t left_length = strlen(left_text);
            size_t right_length = strlen(right_text);
            size_t maximum = (size_t)-1;

            if (
                right_length > maximum - 2 ||
                left_length > maximum - right_length - 2
            )
            {
                set_runtime_error(
                    expr,
                    "string concatenation result is too large"
                );

                value_free(&left);
                value_free(&right);
                return value_none();
            }

            size_t result_length =
                left_length + 1 + right_length;

            char *result = malloc(result_length + 1);

            if (!result)
            {
                set_runtime_error(
                    expr,
                    "out of memory while concatenating strings"
                );

                value_free(&left);
                value_free(&right);
                return value_none();
            }

            memcpy(result, left_text, left_length);
            result[left_length] = ' ';

            memcpy(
                result + left_length + 1,
                right_text,
                right_length
            );

            result[result_length] = '\0';

            Value combined = value_string(result);

            free(result);
            value_free(&left);
            value_free(&right);

            if (combined.type == VALUE_NONE)
            {
                set_runtime_error(
                    expr,
                    "out of memory while creating concatenated string"
                );
                return value_none();
            }

            return combined;
        }

        /*
         * Relational comparisons require numbers.
         *
         * Equality is handled separately below and may compare
         * values of the same supported type.
         */
        if (
            (
                expr->operator == TOKEN_GREATER ||
                expr->operator == TOKEN_LESS ||
                expr->operator == TOKEN_GREATER_EQUAL ||
                expr->operator == TOKEN_LESS_EQUAL
            ) &&
            (
                left.type != VALUE_NUMBER ||
                right.type != VALUE_NUMBER
            )
        )
        {
            const char *op = "<";

            if (expr->operator == TOKEN_GREATER)
                op = ">";
            else if (expr->operator == TOKEN_GREATER_EQUAL)
                op = ">=";
            else if (expr->operator == TOKEN_LESS_EQUAL)
                op = "<=";

            char message[128];

            snprintf(
                message,
                sizeof(message),
                "a number is expected after the \"%s\"",
                op
            );

            set_runtime_error(expr, message);

            value_free(&left);
            value_free(&right);

            return value_none();
        }

        /*
         * Numeric / boolean operations.
         *
         * Booleans behave numerically internally:
         *
         * True  = 1
         * False = 0
         *
         * But comparison results are returned as
         * actual VALUE_BOOL values.
         */
        if (
            (
                left.type == VALUE_NUMBER ||
                left.type == VALUE_BOOL
            ) &&
            (
                right.type == VALUE_NUMBER ||
                right.type == VALUE_BOOL
            )
        )
        {
            double l =
                left.number;

            double r =
                right.number;

            double result = 0;

            switch (expr->operator)
            {
                /*
                 * Arithmetic is only valid for numbers.
                 */
                case TOKEN_PLUS:
                    if (
                        left.type != VALUE_NUMBER ||
                        right.type != VALUE_NUMBER
                    )
                    {
                        set_runtime_error(
                            expr,
                            "a number is expected for arithmetic"
                        );
                        value_free(&left);
                        value_free(&right);
                        return value_none();
                    }

                    result = l + r;

                    value_free(&left);
                    value_free(&right);

                    return value_number(result);

                case TOKEN_MINUS:
                    if (
                        left.type != VALUE_NUMBER ||
                        right.type != VALUE_NUMBER
                    )
                    {
                        set_runtime_error(
                            expr,
                            "a number is expected for arithmetic"
                        );
                        value_free(&left);
                        value_free(&right);
                        return value_none();
                    }

                    result = l - r;

                    value_free(&left);
                    value_free(&right);

                    return value_number(result);

                case TOKEN_STAR:
                    if (
                        left.type != VALUE_NUMBER ||
                        right.type != VALUE_NUMBER
                    )
                    {
                        set_runtime_error(
                            expr,
                            "a number is expected for arithmetic"
                        );
                        value_free(&left);
                        value_free(&right);
                        return value_none();
                    }

                    result = l * r;

                    value_free(&left);
                    value_free(&right);

                    return value_number(result);

                case TOKEN_SLASH:
                    if (
                        left.type != VALUE_NUMBER ||
                        right.type != VALUE_NUMBER
                    )
                    {
                        set_runtime_error(
                            expr,
                            "a number is expected for arithmetic"
                        );

                        value_free(&left);
                        value_free(&right);
                        return value_none();
                    }

                    if (r == 0)
                    {
                        set_runtime_error(
                            expr,
                            "LOIS: division by zero"
                        );

                        value_free(&left);
                        value_free(&right);

                        return value_none();
                    }

                    result = l / r;

                    value_free(&left);
                    value_free(&right);

                    return value_number(result);

                case TOKEN_PERCENT:
                    if (
                        left.type != VALUE_NUMBER ||
                        right.type != VALUE_NUMBER
                    )
                    {
                        set_runtime_error(
                            expr,
                            "a number is expected for arithmetic"
                        );

                        value_free(&left);
                        value_free(&right);
                        return value_none();
                    }

                    if (r == 0)
                    {
                        set_runtime_error(
                            expr,
                            "LOIS: modulo by zero"
                        );

                        value_free(&left);
                        value_free(&right);

                        return value_none();
                    }

                    result = fmod(l, r);

                    value_free(&left);
                    value_free(&right);

                    return value_number(result);

                case TOKEN_CARET:
                    if (
                        left.type != VALUE_NUMBER ||
                        right.type != VALUE_NUMBER
                    )
                    {
                        set_runtime_error(
                            expr,
                            "a number is expected for arithmetic"
                        );
                        value_free(&left);
                        value_free(&right);
                        return value_none();
                    }

                    result = pow(l, r);

                    value_free(&left);
                    value_free(&right);

                    return value_number(result);

                /*
                 * Comparisons.
                 */
                case TOKEN_GREATER:
                case TOKEN_LESS:
                case TOKEN_GREATER_EQUAL:
                case TOKEN_LESS_EQUAL:
                    if (
                        left.type != VALUE_NUMBER ||
                        right.type != VALUE_NUMBER
                    )
                    {
                        const char *op = "<";

                        if (expr->operator == TOKEN_GREATER)
                            op = ">";
                        else if (expr->operator == TOKEN_GREATER_EQUAL)
                            op = ">=";
                        else if (expr->operator == TOKEN_LESS_EQUAL)
                            op = "<=";

                        char message[128];

                        snprintf(
                            message,
                            sizeof(message),
                            "a number is expected after the \"%s\"",
                            op
                        );

                        set_runtime_error(expr, message);

                        value_free(&left);
                        value_free(&right);

                        return value_none();
                    }

                    if (expr->operator == TOKEN_GREATER)
                        result = l > r;
                    else if (expr->operator == TOKEN_LESS)
                        result = l < r;
                    else if (expr->operator == TOKEN_GREATER_EQUAL)
                        result = l >= r;
                    else
                        result = l <= r;

                    break;

                case TOKEN_EQUAL_EQUAL:
                case TOKEN_ASSIGN:
                case TOKEN_NOT_EQUAL:
                    if (
                        left.type != right.type
                    )
                    {
                        value_free(&left);
                        value_free(&right);

                        set_runtime_error(
                            expr,
                            "values must have the same type"
                        );

                        return value_none();
                    }

                    if (
                        left.type != VALUE_NUMBER &&
                        left.type != VALUE_BOOL
                    )
                    {
                        value_free(&left);
                        value_free(&right);

                        set_runtime_error(
                            expr,
                            "a number or boolean is expected"
                        );

                        return value_none();
                    }

                    result =
                        (
                            expr->operator == TOKEN_EQUAL_EQUAL ||
                            expr->operator == TOKEN_ASSIGN
                        )
                            ? l == r
                            : l != r;

                    break;

                default:
                    value_free(&left);
                    value_free(&right);

                    return value_none();
            }

            value_free(&left);
            value_free(&right);

            return value_bool(
                result != 0
            );
        }

        /*
         * Boolean equality.
         *
         * True and False are real boolean values.
         * They are compared as booleans, not strings.
         */
        if (
            left.type == VALUE_BOOL &&
            right.type == VALUE_BOOL
        )
        {
            int left_bool =
                left.number != 0;

            int right_bool =
                right.number != 0;

            int result;

            if (
                expr->operator ==
                TOKEN_EQUAL_EQUAL
            )
            {
                result =
                    left_bool == right_bool;
            }
            else if (
                expr->operator ==
                TOKEN_NOT_EQUAL
            )
            {
                result =
                    left_bool != right_bool;
            }
            else
            {
                value_free(&left);
                value_free(&right);

                return value_none();
            }

            value_free(&left);
            value_free(&right);

            return value_bool(result);
        }

        /*
         * String equality.
         */
        if (
            left.type == VALUE_STRING &&
            right.type == VALUE_STRING
        )
        {
            int comparison =
                strcmp(
                    left.string,
                    right.string
                );

            double result;

            if (
                expr->operator ==
                TOKEN_EQUAL_EQUAL
            )
            {
                result =
                    comparison == 0;
            }
            else if (
                expr->operator ==
                TOKEN_NOT_EQUAL
            )
            {
                result =
                    comparison != 0;
            }
            else
            {
                value_free(&left);
                value_free(&right);

                return value_none();
            }

            value_free(&left);
            value_free(&right);

            return value_bool(result != 0);
        }

        value_free(&left);
        value_free(&right);
    }

    return value_none();
}


static int initialize_object_attributes(
    RuntimeClass *class_entry,
    ValueObject *object,
    int depth
)
{
    if (!class_entry || !object || depth > MAX_OOP_CLASSES)
        return 0;

    const char *parent_name =
        class_entry->declaration->parent_class;

    if (parent_name)
    {
        RuntimeClass *parent = find_runtime_class(parent_name);

        if (!parent)
        {
            set_runtime_error(
                NULL,
                "parent class must be declared before its child is used"
            );
            return 0;
        }

        if (!initialize_object_attributes(parent, object, depth + 1))
            return 0;
    }

    Statement *declaration = class_entry->declaration;

    for (int n = 0; n < declaration->attribute_count; n++)
    {
        const char *name = declaration->attributes[n];

        if (!value_object_get(object, name))
        {
            Value initial = value_none();

            if (!value_object_set(object, name, &initial))
            {
                set_runtime_error(NULL, "could not allocate object attribute");
                return 0;
            }
        }
    }

    return 1;
}

static void register_runtime_class(Statement *statement)
{
    if (!statement || !statement->name)
        return;

    if (find_runtime_class(statement->name))
    {
        set_runtime_error(NULL, "class name is already registered");
        return;
    }

    if (runtime_class_count >= MAX_OOP_CLASSES)
    {
        set_runtime_error(NULL, "too many LOIS classes");
        return;
    }

    RuntimeClass *entry = &runtime_classes[runtime_class_count];

    entry->declaration = statement;
    entry->shared_values = value_object_create(statement->name);

    if (!entry->shared_values)
    {
        set_runtime_error(NULL, "could not allocate class attribute storage");
        return;
    }

    runtime_class_count++;

    RuntimeClass *previous_class = active_class;
    active_class = entry;

    for (int n = 0; n < statement->class_attribute_count; n++)
    {
        Value initial = evaluate(statement->class_attribute_values[n]);

        if (runtime_error)
        {
            value_free(&initial);
            break;
        }

        if (!value_object_set(
                entry->shared_values,
                statement->class_attribute_names[n],
                &initial))
        {
            value_free(&initial);
            set_runtime_error(NULL, "could not initialize class attribute");
            break;
        }
    }

    active_class = previous_class;
}


static void remove_oop_scope_variables(int scope_depth)
{
    for (int i = variable_count - 1; i >= 0; i--)
    {
        if (variables[i].scope_depth != scope_depth)
            continue;

        free(variables[i].name);
        value_free(&variables[i].value);

        for (int j = i; j < variable_count - 1; j++)
            variables[j] = variables[j + 1];

        variable_count--;
    }
}

static Value execute_oop_callable(
    RuntimeClass *owner,
    char **parameters,
    int parameter_count,
    Statement *body,
    ValueObject *object,
    Value *arguments,
    int argument_count,
    Expr *origin
)
{
    if (
        !owner ||
        !object ||
        !parameters ||
        parameter_count < 1 ||
        parameter_count != argument_count + 1
    )
    {
        set_runtime_error(origin, "invalid method or constructor argument count");
        return value_none();
    }

    Value *call_values = calloc((size_t)parameter_count, sizeof(Value));

    if (!call_values)
    {
        set_runtime_error(origin, "out of memory while preparing constructor");
        return value_none();
    }

    call_values[0] = value_object(object);

    for (int n = 0; n < argument_count; n++)
    {
        if (!value_copy_try(&arguments[n], &call_values[n + 1]))
        {
            for (int j = 0; j <= n; j++)
                value_free(&call_values[j]);

            free(call_values);
            set_runtime_error(origin, "could not copy constructor argument");
            return value_none();
        }
    }

    int previous_oop_scope_depth = active_oop_scope_depth;

    if (active_oop_scope_depth == INT_MAX)
    {
        for (int n = 0; n < parameter_count; n++)
            value_free(&call_values[n]);

        free(call_values);
        set_runtime_error(origin, "maximum OOP scope depth exceeded");
        return value_none();
    }

    active_oop_scope_depth++;

    Function frame = {0};
    frame.name = owner->declaration->name;
    frame.parameters = parameters;
    frame.parameter_count = parameter_count;

    Variable *saved = NULL;
    int saved_count = 0;
    Value *parameter_values = NULL;

    if (!prepare_function_parameters(
            &frame,
            call_values,
            &saved,
            &saved_count,
            &parameter_values))
    {
        for (int n = 0; n < parameter_count; n++)
            value_free(&call_values[n]);

        free(call_values);
        active_oop_scope_depth = previous_oop_scope_depth;
        set_runtime_error(origin, "could not prepare constructor parameters");
        return value_none();
    }

    for (int n = 0; n < parameter_count; n++)
    {
        set_variable(
            parameters[n],
            parameter_values[n],
            call_values[n].type == VALUE_NUMBER
        );

        parameter_values[n] = value_none();
    }

    for (int n = 0; n < parameter_count; n++)
        value_free(&call_values[n]);

    free(call_values);
    free(parameter_values);

    RuntimeClass *previous_class = active_class;
    ValueObject *previous_instance = active_instance;

    int previous_return_active = return_active;
    Value previous_return_value = value_copy(&callable_return_value);

    value_free(&callable_return_value);
    callable_return_value = value_none();
    return_active = 0;

    active_class = owner;
    active_instance = object;
    callable_depth++;

    execute_statement(body);

    callable_depth--;

    Value result = return_active
        ? value_copy(&callable_return_value)
        : value_none();

    remove_oop_scope_variables(active_oop_scope_depth);

    active_oop_scope_depth = previous_oop_scope_depth;

    restore_function_parameters(saved, saved_count);
    free(saved);

    active_class = previous_class;
    active_instance = previous_instance;

    value_free(&callable_return_value);
    callable_return_value = previous_return_value;
    return_active = previous_return_active;

    return result;
}

static void invoke_constructor(
    RuntimeClass *class_entry,
    ValueObject *object,
    Value *arguments,
    int argument_count,
    Expr *origin
)
{
    if (!class_entry || !object)
        return;

    Statement *declaration = class_entry->declaration;

    /*
     * A class without its own constructor inherits its
     * parent's constructor.
     */
    if (!declaration->constructor_parameters)
    {
        if (declaration->parent_class)
        {
            RuntimeClass *parent =
                find_runtime_class(declaration->parent_class);

            if (!parent)
            {
                set_runtime_error(origin, "parent class is not registered");
                return;
            }

            invoke_constructor(parent, object, arguments, argument_count, origin);
        }
        else if (argument_count != 0)
        {
            set_runtime_error(origin, "class has no constructor accepting arguments");
        }

        return;
    }

    Value result = execute_oop_callable(
        class_entry,
        declaration->constructor_parameters,
        declaration->constructor_parameter_count,
        declaration->constructor_body,
        object,
        arguments,
        argument_count,
        origin
    );

    value_free(&result);
}

static Value construct_object(Expr *expr)
{
    RuntimeClass *class_entry = find_runtime_class(expr->call_name);

    if (!class_entry)
        return value_none();

    int argument_count = expr->call_argument_count;

    Value *arguments = argument_count
        ? calloc((size_t)argument_count, sizeof(Value))
        : NULL;

    if (argument_count && !arguments)
    {
        set_runtime_error(expr, "out of memory while creating object");
        return value_none();
    }

    for (int n = 0; n < argument_count; n++)
    {
        arguments[n] = evaluate(expr->call_arguments[n]);

        if (runtime_error)
        {
            for (int j = 0; j <= n; j++)
                value_free(&arguments[j]);

            free(arguments);
            return value_none();
        }
    }

    ValueObject *object =
        value_object_create(class_entry->declaration->name);

    if (!object)
    {
        for (int n = 0; n < argument_count; n++)
            value_free(&arguments[n]);

        free(arguments);
        set_runtime_error(expr, "could not allocate object");
        return value_none();
    }

    if (initialize_object_attributes(class_entry, object, 0))
        invoke_constructor(class_entry, object, arguments, argument_count, expr);

    for (int n = 0; n < argument_count; n++)
        value_free(&arguments[n]);

    free(arguments);

    if (runtime_error)
        return value_none();

    return value_object(object);
}

static int store_object_member(Expr *target, Value *replacement)
{
    if (
        !target ||
        target->type != EXPR_MEMBER ||
        !replacement
    )
        return 0;

    Value receiver = evaluate(target->left);

    if (receiver.type != VALUE_OBJECT || !receiver.object)
    {
        value_free(&receiver);
        return 0;
    }

    int ok = value_object_set(
        receiver.object,
        target->text,
        replacement
    );

    value_free(&receiver);
    return ok;
}



static OOPMethod *find_oop_method(
    RuntimeClass *class_entry,
    const char *name,
    RuntimeClass **owner_out
)
{
    int depth = 0;

    while (class_entry && depth++ < MAX_OOP_CLASSES)
    {
        for (
            OOPMethod *method = class_entry->declaration->methods;
            method;
            method = method->next
        )
        {
            if (strcmp(method->name, name) == 0)
            {
                if (owner_out)
                    *owner_out = class_entry;

                return method;
            }
        }

        const char *parent_name =
            class_entry->declaration->parent_class;

        class_entry = parent_name
            ? find_runtime_class(parent_name)
            : NULL;
    }

    return NULL;
}

/*
 * Resolve a mutable collection stored either in a variable
 * or in an object's attribute.
 */
static Value *resolve_mutable_set(Expr *target)
{
    if (!target)
        return NULL;

    if (target->type == EXPR_VARIABLE)
    {
        Variable *variable = find_variable(target->text);

        if (variable && variable->value.type == VALUE_SET)
            return &variable->value;

        return NULL;
    }

    if (target->type == EXPR_MEMBER)
    {
        Value receiver = evaluate(target->left);

        if (receiver.type != VALUE_OBJECT || !receiver.object)
        {
            value_free(&receiver);
            return NULL;
        }

        Value *member = value_object_get(receiver.object, target->text);

        value_free(&receiver);

        if (member && member->type == VALUE_SET)
            return member;
    }

    return NULL;
}

static Value evaluate_method_call(Expr *expr)
{
    Value receiver = evaluate(expr->left);

    if (receiver.type != VALUE_OBJECT || !receiver.object)
    {
        set_runtime_error(expr, "method calls require an object");
        value_free(&receiver);
        return value_none();
    }

    RuntimeClass *class_entry =
        find_runtime_class(receiver.object->class_name);

    RuntimeClass *owner = NULL;

    OOPMethod *method = find_oop_method(
        class_entry,
        expr->call_name,
        &owner
    );

    if (!method)
    {
        char message[256];

        snprintf(
            message,
            sizeof(message),
            "class has no method named '%s'",
            expr->call_name
        );

        set_runtime_error(expr, message);
        value_free(&receiver);
        return value_none();
    }

    int argument_count = expr->call_argument_count;

    if (method->parameter_count != argument_count + 1)
    {
        char message[256];

        snprintf(
            message,
            sizeof(message),
            "method %s expects %d argument(s), got %d",
            method->name,
            method->parameter_count - 1,
            argument_count
        );

        set_runtime_error(expr, message);
        value_free(&receiver);
        return value_none();
    }

    Value *arguments = argument_count
        ? calloc((size_t)argument_count, sizeof(Value))
        : NULL;

    if (argument_count && !arguments)
    {
        set_runtime_error(expr, "out of memory while preparing method arguments");
        value_free(&receiver);
        return value_none();
    }

    for (int n = 0; n < argument_count; n++)
    {
        arguments[n] = evaluate(expr->call_arguments[n]);

        if (runtime_error)
        {
            for (int j = 0; j <= n; j++)
                value_free(&arguments[j]);

            free(arguments);
            value_free(&receiver);
            return value_none();
        }
    }

    Value result = execute_oop_callable(
        owner,
        method->parameters,
        method->parameter_count,
        method->body,
        receiver.object,
        arguments,
        argument_count,
        expr
    );

    for (int n = 0; n < argument_count; n++)
        value_free(&arguments[n]);

    free(arguments);
    value_free(&receiver);

    return result;
}

static Value evaluate_output_expr(Expr *expr)
{
    if (!expr)
        return value_none();

    /*
     * Ordinary output text.
     *
     * A literal word is normally printed exactly as written,
     * unless a variable with that exact name exists.
     *
     *     name is mike
     *     output is hello name
     *
     * gives:
     *     hello mike
     */
    if (expr->type == EXPR_LITERAL)
    {
        Variable *variable =
            find_variable(expr->text);

        if (variable)
            return value_copy(&variable->value);

        return value_string(expr->text);
    }

    /*
     * A real variable node still resolves normally.
     */
    if (expr->type == EXPR_VARIABLE)
    {
        Variable *variable =
            find_variable(expr->text);

        if (variable)
            return value_copy(&variable->value);

        return value_string(expr->text);
    }

    /*
     * Output concatenation is represented by +.
     * Evaluate both sides using output semantics so that
     * variables are substituted but ordinary words remain text.
     */
    if (
        expr->type == EXPR_BINARY &&
        expr->operator == TOKEN_PLUS
    )
    {
        Value left =
            evaluate_output_expr(expr->left);

        Value right =
            evaluate_output_expr(expr->right);

        if (
            left.type == VALUE_STRING ||
            right.type == VALUE_STRING
        )
        {
            char left_number[64];
            char right_number[64];

            const char *left_text = "";
            const char *right_text = "";

            if (left.type == VALUE_STRING)
                left_text = left.string ? left.string : "";
            else if (left.type == VALUE_NUMBER)
            {
                snprintf(
                    left_number,
                    sizeof(left_number),
                    "%.15g",
                    left.number
                );
                left_text = left_number;
            }

            if (right.type == VALUE_STRING)
                right_text = right.string ? right.string : "";
            else if (right.type == VALUE_NUMBER)
            {
                snprintf(
                    right_number,
                    sizeof(right_number),
                    "%.15g",
                    right.number
                );
                right_text = right_number;
            }

            size_t left_length = strlen(left_text);
            size_t right_length = strlen(right_text);

            if (left_length > (size_t)-1 - right_length - 1)
            {
                value_free(&left);
                value_free(&right);
                return value_none();
            }

            size_t result_length = left_length + right_length;
            char *buffer = malloc(result_length + 1);

            if (!buffer)
            {
                value_free(&left);
                value_free(&right);
                return value_none();
            }

            memcpy(buffer, left_text, left_length);
            memcpy(buffer + left_length, right_text, right_length);
            buffer[result_length] = '\0';

            Value result = value_none();
            int copied = value_string_try(buffer, &result);

            free(buffer);
            value_free(&left);
            value_free(&right);

            return copied ? result : value_none();
        }

        value_free(&left);
        value_free(&right);
    }

    /*
     * Numbers, booleans, function calls, arithmetic, conditionals,
     * etc. retain normal expression semantics.
     */
    return evaluate(expr);
}

static void execute_output(Expr *expr, int suppress_newline)
{
    if (!expr)
        return;

    Value value =
        evaluate_output_expr(expr);

    /*
     * If evaluation failed, the error has already been
     * reported through set_runtime_error().
     *
     * Do not print VALUE_NONE or add a fake newline.
     */
    if (value.type == VALUE_NONE)
    {
        value_free(&value);
        return;
    }

    print_value(&value);

    value_free(&value);

    if (!suppress_newline)
        lois_print("\n");
}



static void execute_statement(Statement *statement);

static void execute_for(Statement *statement)
{
    if (
        !statement ||
        !statement->start ||
        !statement->finish ||
        !statement->step_statement ||
        !statement->step_statement->expression ||
        !statement->loop_variable
    )
        return;

    Value start_value = evaluate(statement->start);

    if (start_value.type != VALUE_NUMBER)
    {
        fprintf(stderr, "LOIS: for-loop start must be a number\n");
        value_free(&start_value);
        return;
    }

    double finish = 0;

    /*
     * Legacy range endpoints are evaluated once.
     * Comparison conditions are evaluated on every iteration.
     */
    if (!statement->for_condition)
    {
        Value finish_value = evaluate(statement->finish);

        if (finish_value.type != VALUE_NUMBER)
        {
            fprintf(stderr, "LOIS: for-loop finish must be a number\n");
            value_free(&start_value);
            value_free(&finish_value);
            return;
        }

        finish = finish_value.number;
        value_free(&finish_value);
    }

    set_variable(
        statement->loop_variable,
        value_copy(&start_value),
        1
    );

    value_free(&start_value);

    Variable *variable = find_variable(statement->loop_variable);

    if (!variable || variable->value.type != VALUE_NUMBER)
        return;

    /*
     * Determine the direction from the value produced by
     * the step expression at the initial loop value.
     */
    Value next_value = evaluate(statement->step_statement->expression);

    if (next_value.type != VALUE_NUMBER)
    {
        fprintf(stderr, "LOIS: for-loop step must produce a number\n");
        value_free(&next_value);
        return;
    }

    double initial = variable->value.number;
    double proposed = next_value.number;
    value_free(&next_value);

    if (proposed == initial)
    {
        fprintf(stderr, "LOIS: for-loop step must change the loop variable\n");
        return;
    }

    int ascending = proposed > initial;

    unsigned long long iterations = 0;
    const unsigned long long MAX_LOOP_ITERATIONS = 1000000ULL;

    while (1)
    {
        variable = find_variable(statement->loop_variable);

        if (!variable || variable->value.type != VALUE_NUMBER)
        {
            fprintf(
                stderr,
                "LOIS: for loop variable '%s' must remain a number\n",
                statement->loop_variable
            );
            break;
        }

        double current_value = variable->value.number;

        if (statement->for_condition)
        {
            Value condition = evaluate(statement->finish);
            int keep_going = truthy(&condition);
            value_free(&condition);

            if (runtime_error || !keep_going)
                break;
        }
        else if (
            (ascending && current_value > finish) ||
            (!ascending && current_value < finish)
        )
        {
            break;
        }

        execute_statement(statement->body);

        if (runtime_error)
            break;

        if (loop_control == LOOP_CONTROL_STOP)
        {
            loop_control = LOOP_CONTROL_NONE;
            break;
        }

        if (loop_control == LOOP_CONTROL_SKIP)
            loop_control = LOOP_CONTROL_NONE;

        execute_statement(statement->step_statement);

        if (runtime_error)
            break;

        iterations++;

        if (iterations >= MAX_LOOP_ITERATIONS)
        {
            fprintf(stderr, "LOIS: for loop exceeded maximum iteration limit\n");
            break;
        }
    }
}


static void execute_repeat(Statement *statement)
{
    if (!statement || !statement->count)
        return;

    Value count =
        evaluate(statement->count);

    if (
        count.type != VALUE_NUMBER &&
        count.type != VALUE_BOOL
    )
    {
        fprintf(
            stderr,
            "LOIS: repeat count must be a number\n"
        );

        value_free(&count);
        return;
    }

    if (
        !isfinite(count.number) ||
        count.number < (double)INT_MIN ||
        count.number > (double)INT_MAX
    )
    {
        set_runtime_error(
            statement->count,
            "repeat count must be a finite number within the supported integer range"
        );

        value_free(&count);
        return;
    }

    int repetitions = (int)count.number;

    if (
        statement->repeat_additional &&
        repetitions == INT_MAX
    )
    {
        set_runtime_error(
            statement->count,
            "repeat count is too large"
        );

        value_free(&count);
        return;
    }

    if (statement->repeat_additional)
        repetitions++;

    value_free(&count);

    if (repetitions <= 0)
        return;

    for (int i = 0; i < repetitions; i++)
    {
        execute_statement(statement->body);

        if (runtime_error)
            break;

        if (loop_control == LOOP_CONTROL_STOP)
        {
            loop_control = LOOP_CONTROL_NONE;
            break;
        }

        if (loop_control == LOOP_CONTROL_SKIP)
            loop_control = LOOP_CONTROL_NONE;
    }
}



static void execute_if(Statement *statement)
{
    if (!statement)
        return;

    Value condition = evaluate(statement->condition);
    int true_value = truthy(&condition);
    value_free(&condition);

    if (runtime_error)
        return;

    if (true_value)
    {
        execute_statement(statement->body);
        return;
    }

    Statement *cursor = statement;
    Statement *matched_but_if = NULL;
    Statement *else_fallback = NULL;

    while (cursor && cursor->else_body)
    {
        Statement *branch = cursor->else_body;

        if (cursor->else_body_kind == IF_CHAIN_ELSE)
        {
            else_fallback = branch;
            break;
        }

        if (branch->type != STMT_IF)
            break;

        Value branch_condition = evaluate(branch->condition);
        int branch_true = truthy(&branch_condition);
        value_free(&branch_condition);

        if (runtime_error)
            return;

        if (cursor->else_body_kind == IF_CHAIN_ELSE_IF)
        {
            if (branch_true)
            {
                execute_statement(branch->body);
                return;
            }
        }
        else if (cursor->else_body_kind == IF_CHAIN_BUT_IF)
        {
            if (branch_true && !matched_but_if)
                matched_but_if = branch;
        }

        cursor = branch;
    }

    if (matched_but_if)
    {
        execute_statement(matched_but_if->body);
    }
    else if (else_fallback)
    {
        execute_statement(else_fallback);
    }
}

/*
 * WHILE LOOP
 *
 * Re-evaluate the condition before every iteration.
 *
 * Example:
 *
 *     x is 1
 *
 *     while x <= 5
 *     then output is x
 *     x = x + 1
 *
 * The loop keeps executing its body while the
 * condition remains truthy.
 */
static void execute_while(Statement *statement)
{
    /*
     * Safety guard against accidental infinite loops.
     *
     * This is deliberately generous. It prevents a
     * broken program from locking the interpreter
     * forever while still allowing normal loops.
     */
    unsigned long long iterations = 0;

    const unsigned long long MAX_LOOP_ITERATIONS =
        1000000ULL;

    while (1)
    {
        Value condition =
            evaluate(statement->condition);

        int true_value =
            truthy(&condition);

        value_free(&condition);

        if (!true_value)
            break;

        execute_statement(
            statement->body
        );

        if (loop_control == LOOP_CONTROL_STOP)
        {
            loop_control = LOOP_CONTROL_NONE;
            break;
        }

        if (loop_control == LOOP_CONTROL_SKIP)
            loop_control = LOOP_CONTROL_NONE;

        /*
         * A runtime error inside the loop body must stop
         * the loop immediately. Otherwise input failures,
         * invalid indexes, etc. can cause the loop to keep
         * executing until the safety limit is reached.
         */
        if (runtime_error)
            break;

        iterations++;

        if (iterations >= MAX_LOOP_ITERATIONS)
        {
            fprintf(
                stderr,
                "LOIS: loop exceeded maximum iteration limit\n"
            );

            break;
        }
    }
}

static void execute_statement(Statement *statement)
{
    while (statement)
    {
        switch (statement->type)
        {
            case STMT_METHOD_CALL:
            {
                Value result = evaluate(statement->expression);
                value_free(&result);
                break;
            }

            case STMT_SET_ADD:
            {
                Value item = evaluate(statement->expression);

                if (runtime_error)
                {
                    value_free(&item);
                    break;
                }

                Value *destination = resolve_mutable_set(statement->target);

                if (!destination)
                {
                    value_free(&item);
                    set_runtime_error(
                        statement->target,
                        "'add item in' requires an existing set"
                    );
                    break;
                }

                if (!value_set_add(destination, &item))
                {
                    value_free(&item);
                    set_runtime_error(
                        statement->target,
                        "could not add item to set"
                    );
                }

                break;
            }

            case STMT_CLASS:
                register_runtime_class(statement);
                break;

            case STMT_PARENT_CONSTRUCTOR:
            {
                if (!active_class || !active_instance)
                {
                    set_runtime_error(
                        NULL,
                        "'parent constructor' can only run inside a constructor"
                    );
                    break;
                }

                const char *parent_name =
                    active_class->declaration->parent_class;

                RuntimeClass *parent =
                    parent_name ? find_runtime_class(parent_name) : NULL;

                if (!parent)
                {
                    set_runtime_error(NULL, "parent class is not registered");
                    break;
                }

                int count = statement->argument_count;

                Value *arguments = count
                    ? calloc((size_t)count, sizeof(Value))
                    : NULL;

                if (count && !arguments)
                {
                    set_runtime_error(NULL, "out of memory in parent constructor");
                    break;
                }

                for (int n = 0; n < count; n++)
                {
                    arguments[n] = evaluate(statement->arguments[n]);

                    if (runtime_error)
                        break;
                }

                if (!runtime_error)
                    invoke_constructor(parent, active_instance, arguments, count, NULL);

                for (int n = 0; n < count; n++)
                    value_free(&arguments[n]);

                free(arguments);
                break;
            }

            case STMT_ADD:
            {
                if (
                    strcmp(statement->name, "game") != 0 &&
                    strcmp(statement->name, "math") != 0
                )
                {
                    char message[256];

                    snprintf(
                        message,
                        sizeof(message),
                        "LOIS: unknown module '%s'",
                        statement->name
                    );

                    set_runtime_error(NULL, message);
                }

                break;
            }

            case STMT_FUNCTION:
            {
                set_function(
                    statement->name,
                    statement->parameters,
                    statement->parameter_count,
                    statement->expression
                );

                /*
                 * The expression belongs to the parser tree.
                 * Do not free it here.
                 */
                statement->expression = NULL;

                break;
            }

            case STMT_FUNCTION_CALL:
            {
                Function *function =
                    find_function(statement->name);

                if (!function)
                {
                    char message[256];

                    snprintf(
                        message,
                        sizeof(message),
                        "LOIS: no function named %s",
                        statement->name
                    );

                    set_runtime_error(NULL, message);

                    break;
                }

                if (
                    statement->argument_count !=
                    function->parameter_count
                )
                {
                    char message[256];

                    snprintf(
                        message,
                        sizeof(message),
                        "LOIS: function %s expects %d argument(s), got %d",
                        function->name,
                        function->parameter_count,
                        statement->argument_count
                    );

                    set_runtime_error(NULL, message);

                    break;
                }

                /*
                 * Evaluate all arguments BEFORE replacing
                 * the parameter variables.
                 */
                Value *arguments = statement->argument_count
                    ? calloc((size_t)statement->argument_count, sizeof(Value))
                    : NULL;
                if (statement->argument_count && !arguments) {
                    fprintf(stderr, "LOIS: out of memory\n");
                    exit(1);
                }

                for (int i = 0;
                     i < statement->argument_count;
                     i++)
                {
                    arguments[i] =
                        evaluate(
                            statement->arguments[i]
                        );

                    if (arguments[i].type == VALUE_NONE)
                    {
                        for (int j = 0; j < i; j++)
                            value_free(&arguments[j]);
                        free(arguments);
                        arguments = NULL;
                        break;
                    }
                }

                if (!arguments && statement->argument_count)
                    break;

                if (interpreter_had_error())
                {
                    free(arguments);
                    break;
                }

                /*
                 * Save existing variables with the same
                 * names as parameters.
                 */
                Variable *saved = NULL;
                int saved_count = 0;
                Value *parameter_values = NULL;

                if (!prepare_function_parameters(
                        function,
                        arguments,
                        &saved,
                        &saved_count,
                        &parameter_values))
                {
                    set_runtime_error(
                        NULL,
                        "out of memory while preparing function parameters"
                    );

                    for (int i = 0; i < statement->argument_count; i++)
                        value_free(&arguments[i]);

                    free(arguments);
                    break;
                }

                for (int i = 0; i < function->parameter_count; i++)
                {
                    set_variable(
                        function->parameters[i],
                        parameter_values[i],
                        arguments[i].type == VALUE_NUMBER
                    );

                    parameter_values[i] = value_none();
                }

                Value result;

                if (function->expression)
                {
                    result =
                        evaluate(
                            function->expression
                        );
                }
                else
                {
                    result =
                        value_number(0);
                }

                /*
                 * Remove temporary parameter variables.
                 */
                for (int i = 0;
                     i < function->parameter_count;
                     i++)
                {
                    Variable *variable =
                        find_variable(
                            function->parameters[i]
                        );

                    if (variable)
                    {
                        value_free(
                            &variable->value
                        );

                        free(variable->name);

                        int index =
                            (int)(variable - variables);

                        for (int j = index;
                             j < variable_count - 1;
                             j++)
                        {
                            variables[j] =
                                variables[j + 1];
                        }

                        variable_count--;
                    }
                }

                restore_function_parameters(saved, saved_count);

                for (int i = 0;
                     i < statement->argument_count;
                     i++)
                {
                    value_free(&arguments[i]);
                }

                free(arguments);
                free(saved);
                free(parameter_values);

                print_value(&result);
                lois_print("\n");

                value_free(&result);

                break;
            }

            case STMT_RETURN:
            {
                /*
                 * Return is currently an expression result.
                 *
                 * Bare "return" means 0.
                 */
                Value result;

                if (statement->expression)
                {
                    result =
                        evaluate(
                            statement->expression
                        );
                }
                else
                {
                    result =
                        value_number(0);
                }

                if (callable_depth > 0)
                {
                    value_free(&callable_return_value);
                    callable_return_value = result;
                    return_active = 1;
                }
                else
                {
                    print_value(&result);
                    lois_print("\n");
                    value_free(&result);
                }

                break;
            }

            case STMT_ASSIGN:
            {
                /*
                 * Replace or append an indexed set element.
                 */
                if (statement->target && statement->expression)
                {
                    Value replacement = evaluate(statement->expression);

                    if (statement->target->type == EXPR_MEMBER)
                    {
                        if (!store_object_member(statement->target, &replacement))
                            set_runtime_error(statement->target, "could not assign object member");

                        value_free(&replacement);
                        break;
                    }

                    if (statement->extra &&
                        strcasecmp(statement->extra, "num") == 0 &&
                        replacement.type != VALUE_NUMBER &&
                        replacement.type != VALUE_SET)
                    {
                        set_runtime_error(
                            statement->target,
                            "numeric set assignment requires a number or set"
                        );
                        value_free(&replacement);
                        break;
                    }

                    if (!store_set_destination(statement->target, &replacement))
                    {
                        set_runtime_error(
                            statement->target,
                            "invalid set destination or index; indexes must exist or be the next element"
                        );
                    }

                    value_free(&replacement);
                    break;
                }

                /*
                 * Compound assignments:
                 *
                 *     health += amount
                 *     self.health -= amount
                 */
                if (
                    statement->extra &&
                    strcmp(statement->extra, "compound") == 0
                )
                {
                    Expr *left = statement->expression
                        ? statement->expression->left
                        : NULL;

                    Value replacement = evaluate(statement->expression);

                    if (left && left->type == EXPR_MEMBER)
                    {
                        if (!store_object_member(left, &replacement))
                            set_runtime_error(left, "could not update object member");
                    }
                    else if (left && left->type == EXPR_VARIABLE)
                    {
                        assign_named_value(statement->name, &replacement, 1);
                    }
                    else
                    {
                        set_runtime_error(statement->expression, "invalid compound assignment target");
                    }

                    value_free(&replacement);
                    break;
                }

                /*
                 * Convert an existing variable to text or num.
                 */
                if (
                    statement->extra &&
                    (
                        strcmp(statement->extra, "cast_num") == 0 ||
                        strcmp(statement->extra, "cast_text") == 0
                    )
                )
                {
                    int cast_to_num =
                        strcmp(statement->extra, "cast_num") == 0;

                    Variable *existing =
                        find_variable(statement->name);

                    if (!existing)
                    {
                        set_variable(
                            statement->name,
                            cast_to_num
                                ? value_number(0)
                                : value_string(""),
                            cast_to_num
                        );
                        break;
                    }

                    Value converted = value_none();

                    if (cast_to_num)
                    {
                        if (existing->value.type == VALUE_NUMBER)
                        {
                            converted = value_copy(&existing->value);
                        }
                        else if (existing->value.type == VALUE_BOOL)
                        {
                            converted = value_number(existing->value.number);
                        }
                        else if (existing->value.type == VALUE_STRING)
                        {
                            char *end = NULL;
                            char *start = existing->value.string;

                            while (
                                *start == ' ' ||
                                *start == '\t' ||
                                *start == '\n' ||
                                *start == '\r'
                            )
                                start++;

                            double number = strtod(start, &end);

                            while (
                                end && (
                                    *end == ' ' ||
                                    *end == '\t' ||
                                    *end == '\n' ||
                                    *end == '\r'
                                )
                            )
                                end++;

                            if (
                                end == start ||
                                !end ||
                                *end != '\0' ||
                                !isfinite(number)
                            )
                            {
                                fprintf(
                                    stderr,
                                    "LOIS: cannot cast text to num for %s\n",
                                    statement->name
                                );
                                runtime_error = 1;
                                break;
                            }

                            converted = value_number(number);
                        }
                        else
                        {
                            fprintf(
                                stderr,
                                "LOIS: cannot cast this value to num for %s\n",
                                statement->name
                            );
                            runtime_error = 1;
                            break;
                        }

                        set_variable(statement->name, converted, 1);
                        break;
                    }

                    if (existing->value.type == VALUE_STRING)
                    {
                        converted = value_copy(&existing->value);
                    }
                    else if (existing->value.type == VALUE_NUMBER)
                    {
                        char buffer[64];
                        snprintf(
                            buffer,
                            sizeof(buffer),
                            "%.15g",
                            existing->value.number
                        );
                        converted = value_string(buffer);
                    }
                    else if (existing->value.type == VALUE_BOOL)
                    {
                        converted = value_string(
                            existing->value.number ? "True" : "False"
                        );
                    }
                    else
                    {
                        fprintf(
                            stderr,
                            "LOIS: cannot cast this value to text for %s\n",
                            statement->name
                        );
                        runtime_error = 1;
                        break;
                    }

                    set_variable(statement->name, converted, 0);
                    break;
                }

                /*
                 * x = expression
                 *
                 * Always numeric.
                 */
                if (
                    statement->extra &&
                    strcasecmp(
                        statement->extra,
                        "num"
                    ) == 0 &&
                    statement->expression
                )
                {
                    Value value =
                        evaluate(
                            statement->expression
                        );

                    if (
                        value.type != VALUE_NUMBER &&
                        value.type != VALUE_SET
                    )
                    {
                        fprintf(
                            stderr,
                            "LOIS: expected a number or set in assignment to %s\n",
                            statement->name
                        );

                        value_free(&value);
                        break;
                    }

                    assign_named_value(
                        statement->name,
                        &value,
                        1
                    );

                    value_free(&value);
                    break;
                }

                /*
                 * name is num
                 */
                if (
                    statement->extra &&
                    strcasecmp(
                        statement->extra,
                        "num"
                    ) == 0
                )
                {
                    set_variable(
                        statement->name,
                        value_number(0),
                        1
                    );

                    break;
                }

                Value value =
                    evaluate(
                        statement->expression
                    );

                assign_named_value(
                    statement->name,
                    &value,
                    value.type == VALUE_NUMBER
                );

                value_free(&value);
                break;
            }

            case STMT_INPUT:
            {
                char buffer[1024];

                /*
                 * Only show a prompt when one was explicitly
                 * supplied with:
                 *
                 * input is name for "Enter your name"
                 */
                if (statement->expression)
                {
                    Value prompt =
                        evaluate(statement->expression);

                    if (prompt.type == VALUE_STRING)
                        lois_output_write(prompt.string);

                    value_free(&prompt);
                }

#ifdef __EMSCRIPTEN__
                int web_input_ok =
                    lois_web_readline(
                        buffer,
                        sizeof(buffer)
                    );

                if (web_input_ok)
                {
                    buffer[
                        sizeof(buffer) - 1
                    ] = '\0';

                    /*
                     * An empty line is still valid input.
                     * Give it a temporary newline so the
                     * common input-processing block below
                     * accepts it.
                     */
                    if (buffer[0] == '\0')
                        buffer[0] = '\n';
                }
                else
                {
                    buffer[0] = '\0';
                }

                if (web_input_ok)
#else
                lois_output_flush();

                if (
                    fgets(
                        buffer,
                        sizeof(buffer),
                        stdin
                    )
                )
#endif
                {
                    buffer[
                        strcspn(
                            buffer,
                            "\n"
                        )
                    ] = '\0';

                    if (
                        statement->extra &&
                        strcmp(
                            statement->extra,
                            "num"
                        ) == 0
                    )
                    {
                        char *end;

                        double number =
                            strtod(
                                buffer,
                                &end
                            );

                        while (*end == ' ' || *end == '\t')
                            end++;

                        if (
                            end == buffer ||
                            *end != '\0'
                        )
                        {
                            char message[256];

                            snprintf(
                                message,
                                sizeof(message),
                                "input for %s requires a number",
                                statement->name
                            );

                            set_runtime_error(
                                statement->expression,
                                message
                            );

                            break;
                        }

                        /*
                         * Indexed set input:
                         *
                         *     input = numbers(1)
                         *     input = numbers(i)
                         *
                         * The parser stores the destination in
                         * statement->target. A normal input such as
                         * "input = age" has no target and keeps the
                         * existing variable behavior.
                         */
                        if (statement->target)
                        {
                            Value replacement = value_number(number);

                            if (!store_set_destination(statement->target, &replacement))
                            {
                                value_free(&replacement);
                                set_runtime_error(
                                    statement->target,
                                    "invalid set destination or index; indexes must exist or be the next element"
                                );
                            }
                        }
                        else
                        {
                            set_variable(
                                statement->name,
                                value_number(number),
                                1
                            );
                        }
                    }
                    else
                    {
                        if (statement->target)
                        {
                            Value replacement = value_none();

                            if (!value_string_try(buffer, &replacement))
                            {
                                set_runtime_error(
                                    statement->target,
                                    "out of memory while creating input value"
                                );
                            }
                            else if (!store_set_destination(statement->target, &replacement))
                            {
                                value_free(&replacement);
                                set_runtime_error(
                                    statement->target,
                                    "invalid set destination or index; indexes must exist or be the next element"
                                );
                            }
                        }
                        else
                        {
                            set_variable(
                                statement->name,
                                value_string(buffer),
                                0
                            );
                        }
                    }
                }
                else
                {
                    char message[256];

                    snprintf(
                        message,
                        sizeof(message),
                        "could not read input for %s",
                        statement->name
                    );

                    set_runtime_error(
                        statement->expression,
                        message
                    );
                }

                break;
            }

            case STMT_OUTPUT:
                execute_output(
                    statement->expression,
                    statement->suppress_newline
                );
                break;

            case STMT_IF:
                execute_if(statement);
                break;

            case STMT_REPEAT:
                execute_repeat(statement);
                break;

            case STMT_WHILE:
                execute_while(statement);
                break;

            case STMT_FOR:
                execute_for(statement);
                break;

            case STMT_STOP:
                loop_control = LOOP_CONTROL_STOP;
                break;

            case STMT_SKIP:
                loop_control = LOOP_CONTROL_SKIP;
                break;
        }

        if (
            runtime_error ||
            loop_control != LOOP_CONTROL_NONE ||
            return_active
        )
            break;

        statement =
            statement->next;
    }
}

void interpreter_run(Statement *program)
{
    runtime_error = 0;
    loop_control = LOOP_CONTROL_NONE;
    variable_count = 0;

    runtime_class_count = 0;
    active_class = NULL;
    active_instance = NULL;
    callable_depth = 0;
    active_oop_scope_depth = 0;
    return_active = 0;

    value_free(&callable_return_value);
    callable_return_value = value_none();

    execute_statement(program);

    for (int i = 0; i < variable_count; i++)
    {
        free(variables[i].name);

        value_free(
            &variables[i].value
        );
    }

    variable_count = 0;

    /* All object references are now out of scope. */
    value_objects_free();

    runtime_class_count = 0;
    active_class = NULL;
    active_instance = NULL;
    active_oop_scope_depth = 0;

    free_functions();
}
