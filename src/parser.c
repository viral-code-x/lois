#define _GNU_SOURCE

#include "parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

static Token *current(void);
static void free_expr(Expr *expr);
static void recover_to_next_line(void);

static int parser_error_count = 0;

int parser_had_error(void)
{
    return parser_error_count > 0;
}

static void parser_error(const char *format, ...)
{
    va_list args;

    parser_error_count++;

    fprintf(stderr, "in line number %d\n", current()->line);

    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);

    fprintf(stderr, "\n");
}

static TokenList *tokens;
static int position;

/* Parameters currently being parsed in an equation-style function. */
static char **active_function_parameters;
static int active_function_parameter_count;

static int is_active_function_parameter(const char *word)
{
    for (int i = 0; i < active_function_parameter_count; i++) {
        if (strcmp(active_function_parameters[i], word) == 0)
            return 1;
    }

    return 0;
}

static Token *current(void)
{
    return &tokens->tokens[position];
}

static Token *peek(int offset)
{
    int index = position + offset;

    if (index < 0)
        index = 0;

    if (index >= tokens->count)
        index = tokens->count - 1;

    return &tokens->tokens[index];
}

static void advance(void)
{
    if (current()->type != TOKEN_EOF)
        position++;
}

static int word_is(const char *word)
{
    return
        current()->type == TOKEN_WORD &&
        strcasecmp(current()->text, word) == 0;
}


static int is_reserved_word(const char *word)
{
    static const char *reserved[] =
    {
        "with",
        "join",
        "is",
        "num",
        "text",
        "function",
        "class",
        "from",
        "has",
        "attributes",
        "constructor",
        "method",
        "parent",
        "end",
        "if",
        "then",
        "else",
        "but",
        "while",
        "for",
        "repeat",
        "return",
        "output",
        "input",
        "and",
        "or",
        "not",
        "True",
        "False"
    };

    for (
        size_t i = 0;
        i < sizeof(reserved) / sizeof(reserved[0]);
        i++
    )
    {
        if (strcasecmp(word, reserved[i]) == 0)
            return 1;
    }

    return 0;
}

static int peek_word_is(int offset, const char *word)
{
    return
        peek(offset)->type == TOKEN_WORD &&
        strcasecmp(peek(offset)->text, word) == 0;
}

static void skip_newlines(void)
{
    while (current()->type == TOKEN_NEWLINE)
        advance();
}

static Expr *new_expr(ExprType type)
{
    Expr *expr =
        calloc(1, sizeof(Expr));

    if (!expr)
    {
        fprintf(stderr, "LOIS: out of memory\n");
        exit(1);
    }

    expr->type = type;
    expr->line = current()->line;

    return expr;
}

static Expr *make_binary(
    Expr *left,
    Expr *right,
    TokenType operator
)
{
    Expr *expr =
        new_expr(EXPR_BINARY);

    expr->left = left;
    expr->right = right;
    expr->operator = operator;

    if (left)
        expr->line = left->line;

    return expr;
}

static Expr *make_unary(
    Expr *right,
    TokenType operator
)
{
    Expr *expr =
        new_expr(EXPR_UNARY);

    expr->right = right;
    expr->operator = operator;

    return expr;
}

static Expr *make_call(
    const char *name,
    Expr **arguments,
    int argument_count
)
{
    Expr *expr = new_expr(EXPR_CALL);

    expr->call_name = strdup(name);
    if (!expr->call_name)
    {
        fprintf(stderr, "LOIS: out of memory\\n");
        exit(1);
    }

    expr->call_argument_count = argument_count;
    expr->call_arguments = arguments;

    return expr;
}

static int is_comparison_operator(TokenType type)
{
    return
        type == TOKEN_GREATER ||
        type == TOKEN_LESS ||
        type == TOKEN_GREATER_EQUAL ||
        type == TOKEN_LESS_EQUAL ||
        type == TOKEN_EQUAL_EQUAL ||
        type == TOKEN_NOT_EQUAL;
}

static void append_comparison(
    Expr *chain,
    Expr *operand,
    TokenType operator
)
{
    int count = chain->chain_count;

    Expr **operands = realloc(
        chain->chain_operands,
        (size_t)(count + 1) * sizeof(Expr *)
    );

    if (!operands)
    {
        fprintf(stderr, "LOIS: out of memory\n");
        exit(1);
    }

    chain->chain_operands = operands;

    TokenType *operators = realloc(
        chain->chain_operators,
        (size_t)count * sizeof(TokenType)
    );

    if (!operators)
    {
        fprintf(stderr, "LOIS: out of memory\n");
        exit(1);
    }

    chain->chain_operators = operators;
    chain->chain_operators[count - 1] = operator;
    chain->chain_operands[count] = operand;
    chain->chain_count++;
}


static int precedence(TokenType type)
{
    switch (type)
    {
        case TOKEN_PLUS:
        case TOKEN_MINUS:
            return 10;

        case TOKEN_STAR:
        case TOKEN_SLASH:
        case TOKEN_PERCENT:
            return 20;

        case TOKEN_CARET:
            return 30;

        case TOKEN_GREATER:
        case TOKEN_LESS:
        case TOKEN_GREATER_EQUAL:
        case TOKEN_LESS_EQUAL:
        case TOKEN_EQUAL_EQUAL:
        case TOKEN_NOT_EQUAL:
            return 5;

        case TOKEN_AND:
            return 3;

        case TOKEN_OR:
            return 2;

        default:
            return -1;
    }
}


/*
 * Postfix operators.
 *
 * Factorial is deliberately postfix:
 *
 *     5!
 *     x!
 *     (2 + 3)!
 *
 * It is NOT logical NOT.
 * Logical negation remains the word "not".
 */
static Expr *parse_primary(void);
static Expr *parse_expression(int minimum_precedence);


static int parse_postfix_arguments(
    Expr ***arguments_out,
    int *count_out
)
{
    Expr **arguments = NULL;
    int count = 0;
    int capacity = 0;

    if (current()->type != TOKEN_LPAREN)
        return 0;

    advance();

    while (current()->type != TOKEN_RPAREN)
    {
        if (current()->type == TOKEN_EOF ||
            current()->type == TOKEN_NEWLINE)
        {
            parser_error("LOIS: expected ')' after method arguments");
            goto failure;
        }

        Expr *argument = parse_expression(0);

        if (!argument)
        {
            parser_error("LOIS: expected method argument");
            goto failure;
        }

        if (count >= capacity)
        {
            int next_capacity = capacity == 0 ? 4 : capacity * 2;
            Expr **next = realloc(
                arguments,
                (size_t)next_capacity * sizeof(Expr *)
            );

            if (!next)
            {
                free_expr(argument);
                fprintf(stderr, "LOIS: out of memory\n");
                exit(1);
            }

            arguments = next;
            capacity = next_capacity;
        }

        arguments[count++] = argument;

        if (current()->type == TOKEN_RPAREN)
            break;

        if (current()->type != TOKEN_COMMA)
        {
            parser_error("LOIS: expected ',' or ')' in method call");
            goto failure;
        }

        advance();
    }

    advance();

    *arguments_out = arguments;
    *count_out = count;
    return 1;

failure:
    for (int i = 0; i < count; i++)
        free_expr(arguments[i]);

    free(arguments);
    return 0;
}

static Expr *parse_postfix(void)
{
    Expr *expr = parse_primary();

    if (!expr)
        return NULL;

    while (1)
    {

        /*
         * Native object member access:
         *
         *     player.health
         *     self.name
         *
         * Native method-call expression:
         *
         *     target.take_damage(amount)
         */
        if (current()->type == TOKEN_DOT)
        {
            advance();

            if (current()->type != TOKEN_WORD)
            {
                parser_error("LOIS: expected member name after '.'");
                free_expr(expr);
                return NULL;
            }

            char *member_name = strdup(current()->text);

            if (!member_name)
            {
                fprintf(stderr, "LOIS: out of memory\n");
                exit(1);
            }

            advance();

            if (current()->type == TOKEN_LPAREN)
            {
                Expr **arguments = NULL;
                int argument_count = 0;

                if (!parse_postfix_arguments(
                        &arguments,
                        &argument_count))
                {
                    free(member_name);
                    free_expr(expr);
                    return NULL;
                }

                Expr *method = new_expr(EXPR_METHOD_CALL);
                method->left = expr;
                method->call_name = member_name;
                method->call_arguments = arguments;
                method->call_argument_count = argument_count;

                expr = method;
            }
            else
            {
                Expr *member_expr = new_expr(EXPR_MEMBER);
                member_expr->left = expr;
                member_expr->text = member_name;

                expr = member_expr;
            }

            continue;
        }

        if (current()->type == TOKEN_FACTORIAL)
        {
            advance();

            expr = make_unary(
                expr,
                TOKEN_FACTORIAL
            );

            continue;
        }

        /*
         * Chained set indexing:
         *
         *     numbers(1)
         *     nested(1)(2)
         *     get_set()(2)
         *
         * The first call remains EXPR_CALL.
         * Further parentheses index its result.
         */
        if (current()->type == TOKEN_LPAREN)
        {
            advance();

            Expr *index = parse_expression(0);

            if (!index)
            {
                free_expr(expr);
                return NULL;
            }

            if (current()->type != TOKEN_RPAREN)
            {
                fprintf(
                    stderr,
                    "LOIS: expected ')' after set index\\n"
                );

                free_expr(expr);
                free_expr(index);
                return NULL;
            }

            advance();

            Expr *indexed = new_expr(EXPR_INDEX);
            indexed->left = expr;
            indexed->right = index;

            expr = indexed;
            continue;
        }

        break;
    }

    return expr;
}

static Expr *parse_postfix(void);
static Statement *parse_statement(void);
static Statement *new_statement(StatementType type);
static Statement *parse_add_statement(void)
{
    if (!word_is("add"))
        return NULL;

    advance();

    int saved_position = position;
    Expr *item = parse_expression(0);

    if (item && word_is("in"))
    {
        advance();

        Expr *destination = parse_postfix();

        if (!destination)
        {
            parser_error("LOIS: expected collection after 'in'");
            free_expr(item);
            return NULL;
        }

        if (
            current()->type != TOKEN_NEWLINE &&
            current()->type != TOKEN_EOF
        )
        {
            parser_error("LOIS: unexpected content after collection insertion");
            free_expr(item);
            free_expr(destination);
            return NULL;
        }

        Statement *statement = new_statement(STMT_SET_ADD);
        statement->expression = item;
        statement->target = destination;
        return statement;
    }

    free_expr(item);
    position = saved_position;

    if (current()->type != TOKEN_WORD)
    {
        parser_error("LOIS: expected module name after 'add'");
        return NULL;
    }

    Statement *statement = new_statement(STMT_ADD);
    statement->name = strdup(current()->text);
    advance();

    if (
        current()->type != TOKEN_NEWLINE &&
        current()->type != TOKEN_EOF
    )
    {
        parser_error("LOIS: unexpected text after module name");
        parser_free(statement);
        return NULL;
    }

    return statement;
}




/*
 * Conditional expression:
 *
 *     if condition then value else value
 *
 * Example:
 *
 *     if n <= 1 then 1 else n * factorial(n-1)
 */
static Expr *parse_conditional_expression(void)
{
    if (!word_is("if"))
        return NULL;

    advance(); /* if */

    Expr *condition =
        parse_expression(0);

    if (!condition)
    {
        parser_error(
            "LOIS: expected condition after 'if'"
        );

        return NULL;
    }

    if (!word_is("then"))
    {
        parser_error(
            "LOIS: expected 'then' in conditional expression"
        );

        return NULL;
    }

    advance(); /* then */

    Expr *then_expr =
        parse_expression(0);

    if (!then_expr)
    {
        parser_error(
            "LOIS: expected expression after 'then'"
        );

        return NULL;
    }

    if (!word_is("else"))
    {
        parser_error(
            "LOIS: expected 'else' in conditional expression"
        );

        return NULL;
    }

    advance(); /* else */

    Expr *else_expr =
        parse_expression(0);

    if (!else_expr)
    {
        parser_error(
            "LOIS: expected expression after 'else'"
        );

        return NULL;
    }

    Expr *expr =
        new_expr(EXPR_CONDITIONAL);

    expr->condition = condition;
    expr->left = then_expr;
    expr->right = else_expr;

    return expr;
}


static int word_exact(const char *word)
{
    return
        current()->type == TOKEN_WORD &&
        strcmp(current()->text, word) == 0;
}

static Expr *parse_set_literal(void)
{
    /*
     * LOIS set literal:
     *
     *     {1,2,3,4}
     *
     * Elements are expressions separated by commas.
     */
    if (current()->type != TOKEN_LBRACE)
        return NULL;

    advance(); /* { */

    Expr *set = new_expr(EXPR_SET);

    set->left = NULL;
    set->right = NULL;

    /*
     * Store the elements as a linked expression chain:
     *
     * set->left = first element
     * element->right = next element
     */
    Expr *tail = NULL;

    if (current()->type == TOKEN_RBRACE)
    {
        advance();
        return set;
    }

    while (1)
    {
        Expr *element = parse_expression(0);

        if (!element)
        {
            fprintf(stderr, "LOIS: invalid set element\n");
            return set;
        }

        if (!set->left)
            set->left = element;
        else
            tail->right = element;

        tail = element;

        if (current()->type == TOKEN_COMMA)
        {
            advance();
            continue;
        }

        if (current()->type == TOKEN_RBRACE)
        {
            advance();
            break;
        }

        fprintf(stderr, "LOIS: expected ',' or '}' in set\n");
        break;
    }

    return set;
}

static Expr *parse_primary(void)
{
    Token *token =
        current();

    /*
     * Conditional expression:
     *
     *     if condition then value else value
     */
    if (word_is("if"))
        return parse_conditional_expression();

    /*
     * Prefix ! is logical NOT.
     *
     *     !True
     *     !False
     *     !x
     *     !(3 > 2)
     *
     * Postfix ! is factorial and is handled by parse_postfix().
     *
     * The lexer gives both forms TOKEN_FACTORIAL because
     * the parser determines whether ! is prefix or postfix
     * based on where it appears.
     */
    if (token->type == TOKEN_FACTORIAL)
    {
        advance();

        Expr *right =
            parse_expression(5);

        if (!right)
            return NULL;

        return make_unary(
            right,
            TOKEN_NOT
        );
    }

    /*
     * Set literal.
     */
    if (token->type == TOKEN_LBRACE)
        return parse_set_literal();

    /*
     * Unary Boolean NOT.
     *
     * "not" is lexed as TOKEN_NOT, so it must be
     * handled before TOKEN_WORD.
     */
    if (token->type == TOKEN_NOT)
    {
        advance();

        Expr *right =
            parse_expression(5);

        if (!right)
            return NULL;

        return make_unary(
            right,
            TOKEN_NOT
        );
    }

    /*
     * String literal.
     */
    if (token->type == TOKEN_STRING)
    {
        Expr *expr =
            new_expr(EXPR_LITERAL);

        expr->text =
            strdup(token->text ? token->text : "");

        if (!expr->text)
        {
            free(expr);
            parser_error("LOIS: out of memory while reading string");
            return NULL;
        }

        advance();

        return expr;
    }

    /*
     * Number literal.
     */
    if (token->type == TOKEN_NUMBER)
    {
        Expr *expr =
            new_expr(EXPR_NUMBER);

        expr->number =
            token->number;

        advance();

        return expr;
    }

    /*
     * Word / variable.
     *
     * "not expression"
     */
    if (token->type == TOKEN_WORD)
    {
        /*
         * Boolean literals are deliberately case-sensitive.
         *
         * True / False  -> boolean
         * true / false  -> ordinary words
         */
        if (word_exact("True"))
        {
            Expr *expr =
                new_expr(EXPR_BOOLEAN);

            expr->number = 1;

            advance();

            return expr;
        }

        if (word_exact("False"))
        {
            Expr *expr =
                new_expr(EXPR_BOOLEAN);

            expr->number = 0;

            advance();

            return expr;
        }

        /*
         * Mathematical constant.
         *
         * pi is a numeric constant, not a variable.
         */
        if (word_exact("pi"))
        {
            Expr *expr =
                new_expr(EXPR_NUMBER);

            expr->number = acos(-1.0);

            advance();

            return expr;
        }

        /*
         * Built-in/user function call.
         *
         * Example:
         *
         *     root(25)
         *     sin(0)
         *     root(sin(0))
         */
        if (peek(1)->type == TOKEN_LPAREN)
        {
            char *name =
                strdup(token->text);

            advance(); /* function name */
            advance(); /* '(' */

            Expr **arguments = NULL;
            int argument_count = 0;
            int argument_capacity = 0;

            /*
             * Parse a dynamically sized argument list.
             */
            if (current()->type != TOKEN_RPAREN)
            {
                while (1)
                {
                    Expr *argument = parse_expression(0);

                    if (!argument)
                    {
                        for (int i = 0; i < argument_count; i++)
                            free_expr(arguments[i]);

                        free(arguments);
                        free(name);
                        return NULL;
                    }

                    if (argument_count == argument_capacity)
                    {
                        int new_capacity =
                            argument_capacity == 0
                                ? 4
                                : argument_capacity * 2;

                        Expr **new_arguments =
                            realloc(
                                arguments,
                                (size_t)new_capacity * sizeof(Expr *)
                            );

                        if (!new_arguments)
                        {
                            fprintf(stderr, "LOIS: out of memory\\n");
                            exit(1);
                        }

                        arguments = new_arguments;
                        argument_capacity = new_capacity;
                    }

                    arguments[argument_count++] = argument;

                    if (current()->type != TOKEN_COMMA)
                        break;

                    advance();

                    if (current()->type == TOKEN_RPAREN)
                    {
                        fprintf(
                            stderr,
                            "LOIS: expected expression after ','\\n"
                        );

                        for (int i = 0; i < argument_count; i++)
                            free_expr(arguments[i]);

                        free(arguments);
                        free(name);
                        return NULL;
                    }
                }
            }

            if (current()->type != TOKEN_RPAREN)
            {
                fprintf(
                    stderr,
                    "LOIS: expected ')' after function arguments\\n"
                );

                for (int i = 0; i < argument_count; i++)
                    free_expr(arguments[i]);

                free(arguments);
                free(name);
                return NULL;
            }

            advance(); /* ')' */

            Expr *call =
                make_call(
                    name,
                    arguments,
                    argument_count
                );

            free(name);

            return call;
        }

        Expr *expr =
            new_expr(EXPR_VARIABLE);

        expr->text =
            strdup(token->text);

        advance();

        return expr;
    }

    /*
     * Unary minus.
     */
    if (token->type == TOKEN_MINUS)
    {
        advance();

        Expr *right =
            parse_postfix();

        if (!right)
            return NULL;

        return make_unary(
            right,
            TOKEN_MINUS
        );
    }

    /*
     * Parenthesized expression.
     */
    if (token->type == TOKEN_LPAREN)
    {
        advance();

        Expr *expr =
            parse_expression(0);

        if (current()->type == TOKEN_RPAREN)
            advance();

        return expr;
    }

    return NULL;
}

static Expr *parse_expression(int minimum_precedence)
{
    /*
     * Conditional expressions are complete expressions.
     *
     *     if condition then value else value
     */
    if (word_is("if"))
        return parse_conditional_expression();

    Expr *left = parse_postfix();

    if (!left)
        return NULL;

    /*
     * This pointer tracks a chain created at this parsing level.
     * Parenthesized chains are not accidentally flattened.
     */
    Expr *comparison_chain = NULL;

    while (1)
    {
        if (
            current()->type == TOKEN_NEWLINE ||
            word_is("then") ||
            word_is("else") ||
            word_is("but")
        )
        {
            break;
        }

        TokenType operator = current()->type;
        int p = precedence(operator);

        if (word_is("and"))
        {
            operator = TOKEN_AND;
            p = 3;
        }
        else if (word_is("or"))
        {
            operator = TOKEN_OR;
            p = 2;
        }

        if (p < minimum_precedence)
            break;

        advance();

        int next_precedence =
            operator == TOKEN_CARET ? p : p + 1;

        Expr *right = parse_expression(next_precedence);

        if (!right)
            break;

        if (is_comparison_operator(operator))
        {
            if (!comparison_chain)
            {
                comparison_chain =
                    new_expr(EXPR_COMPARE_CHAIN);

                comparison_chain->line = left->line;
                comparison_chain->chain_operands =
                    malloc(2 * sizeof(Expr *));
                comparison_chain->chain_operators =
                    malloc(sizeof(TokenType));

                if (
                    !comparison_chain->chain_operands ||
                    !comparison_chain->chain_operators
                )
                {
                    fprintf(stderr, "LOIS: out of memory\\n");
                    exit(1);
                }

                comparison_chain->chain_operands[0] = left;
                comparison_chain->chain_operands[1] = right;
                comparison_chain->chain_operators[0] = operator;
                comparison_chain->chain_count = 2;

                left = comparison_chain;
            }
            else
            {
                append_comparison(
                    comparison_chain,
                    right,
                    operator
                );
            }
        }
        else
        {
            left = make_binary(left, right, operator);
        }
    }

    return left;
}

static Expr *parse_output(void)
{
    /*
     * Output supports normal expressions.
     *
     * Examples:
     *     output is age
     *     output is "Age: " + age
     *     output is x + 5
     *     output is root(25)
     *
     * A multi-word unquoted output such as:
     *     output is hello world
     *
     * remains literal text.
     */

    if (
        current()->type == TOKEN_STRING ||
        current()->type == TOKEN_NUMBER ||
        current()->type == TOKEN_LPAREN ||
        current()->type == TOKEN_MINUS ||
        current()->type == TOKEN_NOT ||
        current()->type == TOKEN_FACTORIAL
    )
    {
        /*
         * Parse the first expression normally.
         *
         * This handles:
         *
         *     "Age: " + age
         *     10 + 20
         *     (x + 1) * 2
         *
         * But output also allows adjacent pieces:
         *
         *     output is "hello" name
         *
         * so consume adjacent words/strings as implicit
         * concatenation using the same internal TOKEN_PLUS
         * representation as explicit +.
         */
        Expr *left = parse_expression(0);

        while (
            current()->type == TOKEN_STRING ||
            current()->type == TOKEN_WORD
        )
        {
            Expr *right = parse_expression(0);

            if (!right)
                return left;

            left = make_binary(
                left,
                right,
                TOKEN_PLUS
            );
        }

        return left;
    }

    if (current()->type == TOKEN_WORD)
    {
        /*
         * Conditional expressions begin with the reserved word "if".
         *
         *     output is if x > 0 then 1 else 2
         */
        if (word_is("if"))
            return parse_expression(0);

        /*
         * A word followed by an operator is an expression.
         */
        if (
            peek(1)->type == TOKEN_PLUS ||
            peek(1)->type == TOKEN_MINUS ||
            peek(1)->type == TOKEN_STAR ||
            peek(1)->type == TOKEN_SLASH ||
            peek(1)->type == TOKEN_PERCENT ||
            peek(1)->type == TOKEN_CARET ||
            peek(1)->type == TOKEN_GREATER ||
            peek(1)->type == TOKEN_LESS ||
            peek(1)->type == TOKEN_GREATER_EQUAL ||
            peek(1)->type == TOKEN_LESS_EQUAL ||
            peek(1)->type == TOKEN_EQUAL_EQUAL ||
            peek(1)->type == TOKEN_NOT_EQUAL ||
            peek(1)->type == TOKEN_AND ||
            peek(1)->type == TOKEN_OR ||
            peek(1)->type == TOKEN_DOT
        )
        {
            Expr *left = parse_expression(0);

            /*
             * Support adjacent pieces after member expressions:
             * self.name " attacks " target.name "!"
             */
            while (
                current()->type == TOKEN_STRING ||
                current()->type == TOKEN_WORD
            )
            {
                Expr *right = parse_expression(0);

                if (!right)
                    return left;

                left = make_binary(left, right, TOKEN_PLUS);
            }

            return left;
        }

        /*
         * A word followed by "(" is a function call.
         */
        if (peek(1)->type == TOKEN_LPAREN)
            return parse_expression(0);

        /*
         * A word followed by a number is still invalid.
         *
         *     output is name 5
         *
         * requires an explicit operator or proper function syntax.
         */
        if (peek(1)->type == TOKEN_NUMBER)
        {
            parser_error(
                "LOIS: function calls require parentheses, e.g. square(5)"
            );

            /*
             * Consume the malformed output so the parser does
             * not reinterpret it as literal text.
             */
            advance();

            return NULL;
        }

        /*
         * A word followed by a string means implicit output
         * concatenation.
         *
         *     output is name "is gay"
         *
         * is equivalent to:
         *
         *     output is name + "is gay"
         */
        if (peek(1)->type == TOKEN_STRING)
        {
            Expr *left = parse_expression(0);

            while (
                current()->type == TOKEN_STRING ||
                current()->type == TOKEN_WORD
            )
            {
                Expr *right = parse_expression(0);

                if (!right)
                    return left;

                left = make_binary(
                    left,
                    right,
                    TOKEN_PLUS
                );
            }

            return left;
        }

        /*
         * A single word is a variable.
         */
        if (
            peek(1)->type == TOKEN_NEWLINE ||
            peek(1)->type == TOKEN_EOF
        )
        {
            return parse_expression(0);
        }
    }

    /*
     * Otherwise collect ordinary words as literal output.
     *
     *     output is hello world
     */
    Expr *left = NULL;

    while (
        current()->type == TOKEN_WORD ||
        current()->type == TOKEN_STRING ||
        current()->type == TOKEN_NUMBER
    )
    {
        Expr *right = NULL;

        if (
            current()->type == TOKEN_STRING ||
            current()->type == TOKEN_NUMBER
        )
        {
            right =
                new_expr(
                    EXPR_LITERAL
                );

            right->text =
                strdup(
                    current()->text
                );

            right->line =
                current()->line;

            advance();
        }
        else
        {
            right =
                new_expr(
                    EXPR_LITERAL
                );

            right->text =
                strdup(
                    current()->text
                );

            right->line =
                current()->line;

            advance();
        }

        if (!left)
        {
            left = right;
        }
        else
        {
            left =
                make_binary(
                    left,
                    right,
                    TOKEN_PLUS
                );
        }
    }

    return left;
}

static Statement *new_statement(StatementType type)
{
    Statement *statement =
        calloc(1, sizeof(Statement));

    if (!statement)
    {
        fprintf(stderr, "LOIS: out of memory\n");
        exit(1);
    }

    statement->type = type;

    return statement;
}

static Statement *parse_output_statement(void)
{
    advance(); /* output */

    /*
     * output is ...
     * output = ...
     *
     * Both forms produce output. The distinction between
     * is and = is handled by the construct that needs it.
     */
    if (word_is("is"))
        advance();
    else if (current()->type == TOKEN_ASSIGN)
        advance();
    else
    {
        parser_error(
            "LOIS: expected 'is' or '=' after 'output'"
        );

        return NULL;
    }

    Statement *statement =
        new_statement(STMT_OUTPUT);

    statement->expression =
        parse_output();

    return statement;
}

static Statement *parse_input_statement(void)
{
    advance(); /* input */

    Statement *statement =
        new_statement(STMT_INPUT);

    /*
     * input is age
     * input = age
     *
     * is  -> string input
     * =   -> numeric input
     */
    if (word_is("is"))
    {
        advance();

        if (current()->type != TOKEN_WORD)
        {
            parser_error("LOIS: expected variable name or set target after 'input is'");
            return statement;
        }

        statement->name =
            strdup(current()->text);

        statement->extra =
            strdup("string");

        if (peek(1)->type == TOKEN_LPAREN)
        {
            statement->target =
                parse_postfix();
        }
        else
        {
            advance();
        }
    }
    else if (current()->type == TOKEN_ASSIGN)
    {
        advance();

        /*
         * input = number(1)
         * input = number(i)
         *
         * Keep the whole destination as an expression so
         * indexed set input can be handled at runtime.
         */
        if (current()->type != TOKEN_WORD)
        {
            parser_error("LOIS: expected variable name or set target after 'input ='");
            return statement;
        }

        statement->name =
            strdup(current()->text);

        statement->extra =
            strdup("num");

        /*
         * If this is a call such as number(1), parse it as
         * the input target.
         */
        if (peek(1)->type == TOKEN_LPAREN)
        {
            statement->target =
                parse_postfix();
        }
        else
        {
            advance();
        }
    }
    else
    {
        parser_error(
            "LOIS: expected 'is' or '=' after 'input'"
        );
        return statement;
    }

    /*
     * Optional input prompt:
     *
     * input is name with "Enter your name"
     *
     * The expression after 'with' is stored as the
     * input message.
     */
    if (word_is("with"))
    {
        advance();

        if (current()->type != TOKEN_STRING)
        {
            parser_error(
                "LOIS: expected quoted input message after 'with'"
            );
            return statement;
        }

        statement->expression =
            parse_primary();
    }

    return statement;
}

static Statement *parse_assignment_statement(void)
{
    /*
     * Post-increment:
     *
     *     i++
     *
     * Treat it as:
     *
     *     i = i + 1
     *
     * so it follows the normal numeric assignment path.
     */
    if (
        current()->type == TOKEN_WORD &&
        peek(1)->type == TOKEN_PLUS &&
        peek(2)->type == TOKEN_PLUS
    )
    {
        Statement *statement =
            new_statement(STMT_ASSIGN);

        statement->name =
            strdup(current()->text);

        statement->extra =
            strdup("num");

        Expr *left =
            new_expr(EXPR_VARIABLE);

        left->text =
            strdup(current()->text);

        advance(); /* variable */
        advance(); /* first + */
        advance(); /* second + */

        Expr *one =
            new_expr(EXPR_NUMBER);

        one->number = 1;

        statement->expression =
            make_binary(
                left,
                one,
                TOKEN_PLUS
            );

        return statement;
    }

    if (current()->type != TOKEN_WORD)
        return NULL;

    char *name =
        strdup(current()->text);

    Statement *statement =
        new_statement(STMT_ASSIGN);

    statement->name = name;

    /*
     * Preserve indexed destinations for writable set elements.
     * parse_postfix handles both set(index) and chained indexing.
     */
    if (
        peek(1)->type == TOKEN_LPAREN ||
        peek(1)->type == TOKEN_DOT
    )
    {
        statement->target = parse_postfix();

        if (!statement->target)
            return statement;
    }
    else
    {
        advance();
    }

    /*
     * name{...}
     *
     * Direct set declaration. Indexing remains name(...).
     */
    if (current()->type == TOKEN_LBRACE)
    {
        statement->expression = parse_set_literal();
        return statement;
    }

    /*
     * Compound numeric assignment:
     *
     *     health += amount
     *     health -= amount
     *
     * Lower these into ordinary numeric expressions so the
     * interpreter keeps one assignment path.
     */
    if (
        current()->type == TOKEN_PLUS_ASSIGN ||
        current()->type == TOKEN_MINUS_ASSIGN
    )
    {
        TokenType operation =
            current()->type == TOKEN_PLUS_ASSIGN
                ? TOKEN_PLUS
                : TOKEN_MINUS;

        advance();

        Expr *left = NULL;

        if (statement->target)
        {
            left = statement->target;
            statement->target = NULL;
        }
        else
        {
            left = new_expr(EXPR_VARIABLE);
            left->text = strdup(statement->name);

            if (!left->text)
            {
                parser_error("LOIS: out of memory in compound assignment");
                parser_free(statement);
                free_expr(left);
                return NULL;
            }
        }

        Expr *right = parse_expression(0);

        if (!right)
        {
            parser_error("LOIS: expected a value after compound assignment");
            free_expr(left);
            parser_free(statement);
            return NULL;
        }

        statement->extra = strdup("compound");
        statement->expression = make_binary(left, right, operation);

        return statement;
    }

    /*
     * name = expression
     *
     * "=" means numeric assignment.
     */
    if (current()->type == TOKEN_ASSIGN)
    {
        advance();

        /*
         * A lone type keyword casts the existing variable.
         * Other assignments retain their existing behavior.
         */
        if (
            current()->type == TOKEN_WORD &&
            (word_is("num") || word_is("text")) &&
            peek(1)->type != TOKEN_PLUS &&
            peek(1)->type != TOKEN_MINUS &&
            peek(1)->type != TOKEN_STAR &&
            peek(1)->type != TOKEN_SLASH &&
            peek(1)->type != TOKEN_PERCENT &&
            peek(1)->type != TOKEN_CARET &&
            peek(1)->type != TOKEN_GREATER &&
            peek(1)->type != TOKEN_LESS &&
            peek(1)->type != TOKEN_GREATER_EQUAL &&
            peek(1)->type != TOKEN_LESS_EQUAL &&
            peek(1)->type != TOKEN_EQUAL_EQUAL &&
            peek(1)->type != TOKEN_NOT_EQUAL &&
            peek(1)->type != TOKEN_AND &&
            peek(1)->type != TOKEN_OR &&
            peek(1)->type != TOKEN_LPAREN
        )
        {
            statement->extra =
                strdup(word_is("num") ? "cast_num" : "cast_text");

            advance();
            return statement;
        }

        statement->extra =
            strdup("num");

        statement->expression =
            parse_expression(0);

        return statement;
    }

    /*
     * name is ...
     */
    if (!word_is("is"))
    {
        free(statement->name);
        free(statement);
        return NULL;
    }

    advance();

    /*
     * Implicit single-parameter function declaration:
     *
     *     abs is function of if x >= 0 then x else 0 - x
     *
     * The expression uses x as its sole parameter.
     */
    if (word_is("function") && peek_word_is(1, "of"))
    {
        advance(); /* function */
        advance(); /* of */

        statement->type = STMT_FUNCTION;
        statement->parameter_count = 1;
        statement->parameters = calloc(1, sizeof(char *));

        if (!statement->parameters)
        {
            fprintf(stderr, "LOIS: out of memory\\n");
            exit(1);
        }

        statement->parameters[0] = strdup("x");

        active_function_parameters = statement->parameters;
        active_function_parameter_count = 1;

        statement->expression = parse_expression(0);

        active_function_parameters = NULL;
        active_function_parameter_count = 0;

        if (!statement->expression)
        {
            parser_error("LOIS: expected expression after 'function of'");
            parser_free(statement);
            return NULL;
        }

        return statement;
    }


    /*
     * A lone type keyword casts an existing variable.
     * If the variable does not exist, the interpreter
     * preserves the old default-initialization behavior.
     */
    if (word_is("num") || word_is("text"))
    {
        statement->extra =
            strdup(word_is("num") ? "cast_num" : "cast_text");

        advance();
        return statement;
    }

    /*
     * name is expression
     *
     * Parse the complete expression here.
     *
     * This is important because:
     *
     *     y is x
     *     z is x + 5
     *     adult is age >= 18
     *     ok is True and False
     *
     * must all become real expression trees.
     *
     * An unresolved bare word is still handled by the
     * interpreter as a string literal, preserving the
     * old behavior for things like:
     *
     *     name is hello
     */
    /*
     * A single bare word after "is" is a literal string.
     *
     *     name is mike
     *
     * stores "mike", rather than trying to resolve mike
     * as a variable.
     *
     * If the word is followed by an operator or function call,
     * parse it as a real expression.
     */
    /*
     * A standalone numeric literal after "is" is text by default.
     */
    if (
        current()->type == TOKEN_NUMBER &&
        peek(1)->type != TOKEN_PLUS &&
        peek(1)->type != TOKEN_MINUS &&
        peek(1)->type != TOKEN_STAR &&
        peek(1)->type != TOKEN_SLASH &&
        peek(1)->type != TOKEN_PERCENT &&
        peek(1)->type != TOKEN_CARET &&
        peek(1)->type != TOKEN_GREATER &&
        peek(1)->type != TOKEN_LESS &&
        peek(1)->type != TOKEN_GREATER_EQUAL &&
        peek(1)->type != TOKEN_LESS_EQUAL &&
        peek(1)->type != TOKEN_EQUAL_EQUAL &&
        peek(1)->type != TOKEN_NOT_EQUAL &&
        peek(1)->type != TOKEN_AND &&
        peek(1)->type != TOKEN_OR
    )
    {
        statement->expression = new_expr(EXPR_LITERAL);
        statement->expression->text = strdup(current()->text);
        advance();
        return statement;
    }

    if (
        current()->type == TOKEN_WORD &&
        !is_active_function_parameter(current()->text) &&
        peek(1)->type != TOKEN_PLUS &&
        peek(1)->type != TOKEN_MINUS &&
        peek(1)->type != TOKEN_STAR &&
        peek(1)->type != TOKEN_SLASH &&
        peek(1)->type != TOKEN_PERCENT &&
        peek(1)->type != TOKEN_CARET &&
        peek(1)->type != TOKEN_GREATER &&
        peek(1)->type != TOKEN_LESS &&
        peek(1)->type != TOKEN_GREATER_EQUAL &&
        peek(1)->type != TOKEN_LESS_EQUAL &&
        peek(1)->type != TOKEN_EQUAL_EQUAL &&
        peek(1)->type != TOKEN_NOT_EQUAL &&
        peek(1)->type != TOKEN_AND &&
        peek(1)->type != TOKEN_OR &&
        peek(1)->type != TOKEN_LPAREN
    )
    {
        statement->expression =
            new_expr(EXPR_LITERAL);

        statement->expression->text =
            strdup(current()->text);

        advance();

        return statement;
    }

    statement->expression =
        parse_expression(0);

    return statement;
}



static Statement *parse_return_statement(void)
{
    /*
     * return
     * return 1
     *
     * "return" by itself always returns 0.
     */

    if (!word_is("return"))
        return NULL;

    advance();

    Statement *statement =
        new_statement(STMT_RETURN);

    if (
        current()->type != TOKEN_NEWLINE &&
        current()->type != TOKEN_EOF
    )
    {
        statement->expression =
            parse_expression(0);
    }

    return statement;
}

static Statement *parse_function_call_statement(void)
{
    /*
     * Function call statement:
     *
     *     function is greet()
     *     function is square(5)
     *     function is add(3, 6)
     *
     * The parenthesized form is mandatory.
     */

    if (
        !word_is("function") ||
        !(
            peek_word_is(1, "is") ||
            peek(1)->type == TOKEN_ASSIGN
        )
    )
        return NULL;

    advance(); /* function */

    if (word_is("is"))
        advance();
    else
        advance(); /* = */

    if (current()->type != TOKEN_WORD)
    {
        parser_error(
            "LOIS: expected function name after 'function is'"
        );

        return NULL;
    }

    Statement *statement =
        new_statement(STMT_FUNCTION_CALL);

    statement->name =
        strdup(current()->text);

    advance();

    if (current()->type != TOKEN_LPAREN)
    {
        parser_error(
            "LOIS: function calls require parentheses, e.g. square(5)"
        );

        parser_free(statement);
        return NULL;
    }

    advance(); /* ( */

    if (current()->type == TOKEN_RPAREN)
    {
        advance();
        return statement;
    }

    while (current()->type != TOKEN_EOF)
    {
        Expr *argument =
            parse_expression(0);

        if (!argument)
        {
            parser_error(
                "LOIS: expected function argument"
            );

            parser_free(statement);
            return NULL;
        }

        Expr **items = realloc(
            statement->arguments,
            (size_t)(statement->argument_count + 1) * sizeof(Expr *)
        );
        if (!items) {
            free_expr(argument);
            fprintf(stderr, "LOIS: out of memory\n");
            exit(1);
        }
        statement->arguments = items;
        statement->arguments[statement->argument_count++] = argument;

        if (current()->type == TOKEN_RPAREN)
        {
            advance();
            return statement;
        }

        /*
         * Arguments must be separated by commas.
         */
        if (current()->type != TOKEN_COMMA)
        {
            parser_error(
                "LOIS: expected ',' or ')' in function call"
            );

            parser_free(statement);
            return NULL;
        }

        advance(); /* comma */
    }

    parser_error(
        "LOIS: expected ')' after function arguments"
    );

    parser_free(statement);
    return NULL;
}

static Statement *parse_loop_control_statement(StatementType type)
{
    advance();
    return new_statement(type);
}

static Statement *parse_statement(void);

static Statement *parse_single_body(void)
{
    skip_newlines();
    return parse_statement();
}

static Statement *parse_if_statement(void)
{
    if (!word_is("if"))
        return NULL;

    advance();

    Statement *statement = new_statement(STMT_IF);

    statement->condition = parse_expression(0);

    if (!statement->condition)
    {
        parser_error("LOIS: expected condition after 'if'");
        parser_free(statement);
        return NULL;
    }

    skip_newlines();

    if (!word_is("then"))
    {
        parser_error("LOIS: expected 'then' after if condition");
        parser_free(statement);
        return NULL;
    }

    advance();

    statement->body = parse_single_body();

    if (!statement->body)
    {
        parser_error("LOIS: expected statement after 'then' in if");
        parser_free(statement);
        return NULL;
    }

    Statement *body_tail = statement->body;

    while (body_tail->next)
        body_tail = body_tail->next;

    /*
     * Every following "then" adds an instruction to this
     * conditional body. Indentation is not used.
     */
    while (1)
    {
        while (
            current()->type != TOKEN_NEWLINE &&
            current()->type != TOKEN_EOF
        )
            advance();

        skip_newlines();

        if (!word_is("then"))
            break;

        advance();

        Statement *next_body = parse_single_body();

        if (!next_body)
        {
            parser_error("LOIS: expected instruction after 'then'");
            parser_free(statement);
            return NULL;
        }

        body_tail->next = next_body;

        while (body_tail->next)
            body_tail = body_tail->next;
    }

    /*
     * else if and but if both continue the same
     * conditional chain. Recursion supports any
     * number of alternatives without changing syntax.
     */
    if (word_is("else"))
    {
        advance();
        skip_newlines();

        if (word_is("if"))
        {
            statement->else_body = parse_if_statement();
            statement->else_body_kind = IF_CHAIN_ELSE_IF;

            if (!statement->else_body)
            {
                parser_free(statement);
                return NULL;
            }

            return statement;
        }

        statement->else_body = parse_single_body();
        statement->else_body_kind = IF_CHAIN_ELSE;

        if (!statement->else_body)
        {
            parser_error("LOIS: expected statement after 'else'");
            parser_free(statement);
            return NULL;
        }

        while (
            current()->type != TOKEN_NEWLINE &&
            current()->type != TOKEN_EOF
        )
        {
            advance();
        }

        return statement;
    }

    if (word_is("but") && peek_word_is(1, "if"))
    {
        advance(); /* but */

        statement->else_body = parse_if_statement();
        statement->else_body_kind = IF_CHAIN_BUT_IF;

        if (!statement->else_body)
        {
            parser_free(statement);
            return NULL;
        }
    }

    return statement;
}

/*
 * Parse:
 *
 *     while condition
 *     then statement
 *
 * The condition uses the normal expression parser,
 * so all existing Boolean/comparison operators work:
 *
 *     while x < 10
 *     then ...
 *
 *     while x >= 1 and x <= 10
 *     then ...
 *
 *     while not False
 *     then ...
 */
static Statement *parse_while_statement(void)
{
    if (!word_is("while"))
        return NULL;

    advance();

    Statement *statement =
        new_statement(STMT_WHILE);

    statement->condition =
        parse_expression(0);

    if (!statement->condition)
    {
        fprintf(stderr, "LOIS: expected condition after 'while'\n");
        parser_free(statement);
        return NULL;
    }

    skip_newlines();

    if (!word_is("then"))
    {
        fprintf(stderr, "LOIS: expected 'then' after while condition\n");
        parser_free(statement);
        return NULL;
    }

    advance();

    Statement *body =
        parse_single_body();

    if (!body)
    {
        fprintf(stderr, "LOIS: expected statement after 'then' in while loop\n");
        parser_free(statement);
        return NULL;
    }

    statement->body = body;

    if (!word_is("then"))
    {
        while (
            current()->type != TOKEN_NEWLINE &&
            current()->type != TOKEN_EOF
        )
        {
            advance();
        }
    }

    Statement *body_tail = body;

    while (1)
    {
        if (current()->type == TOKEN_EOF)
            break;

        if (current()->type == TOKEN_NEWLINE)
            advance();

        /* A blank line ends the while body. */
        if (current()->type == TOKEN_NEWLINE)
            break;

        /* Only an explicit "then" continues the body. */
        if (!word_is("then"))
            break;

        advance();

        Statement *next_body =
            parse_single_body();

        if (!next_body)
            break;

        body_tail->next = next_body;
        body_tail = next_body;

        if (!word_is("then"))
        {
            while (
                current()->type != TOKEN_NEWLINE &&
                current()->type != TOKEN_EOF
            )
            {
                advance();
            }
        }
    }

    /* Keep the loop body separate from outer statements. */
    body_tail->next = NULL;

    return statement;
}

static Statement *parse_for_statement(void)
{
    if (!word_is("for"))
        return NULL;

    advance();

    if (current()->type != TOKEN_WORD)
    {
        parser_error("LOIS: expected loop variable after 'for'");
        return NULL;
    }

    char *loop_variable = strdup(current()->text);
    advance();

    if (current()->type != TOKEN_ASSIGN)
    {
        parser_error("LOIS: expected '=' after for loop variable");
        free(loop_variable);
        return NULL;
    }

    advance();

    Statement *statement = new_statement(STMT_FOR);
    statement->loop_variable = loop_variable;

    statement->start = parse_expression(0);

    if (!statement->start || current()->type != TOKEN_COMMA)
    {
        parser_error("LOIS: expected start expression followed by ',' in for loop");
        parser_free(statement);
        return NULL;
    }

    advance();

    statement->finish = parse_expression(0);

    /*
     * A single '=' in the condition position means equality.
     * Assignment parsing elsewhere remains unchanged.
     */
    if (statement->finish && current()->type == TOKEN_ASSIGN)
    {
        advance();

        Expr *right = parse_expression(0);

        if (!right)
        {
            parser_error("LOIS: expected value after '=' in for condition");
            parser_free(statement);
            return NULL;
        }

        statement->finish = make_binary(
            statement->finish,
            right,
            TOKEN_ASSIGN
        );

        statement->for_condition = 1;
    }
    else if (
        statement->finish &&
        statement->finish->type == EXPR_BINARY &&
        (
            statement->finish->operator == TOKEN_NOT_EQUAL ||
            statement->finish->operator == TOKEN_LESS ||
            statement->finish->operator == TOKEN_GREATER ||
            statement->finish->operator == TOKEN_LESS_EQUAL ||
            statement->finish->operator == TOKEN_GREATER_EQUAL ||
            statement->finish->operator == TOKEN_EQUAL_EQUAL
        )
    )
    {
        statement->for_condition = 1;
    }

    if (!statement->finish || current()->type != TOKEN_COMMA)
    {
        parser_error("LOIS: expected finish expression followed by ',' in for loop");
        parser_free(statement);
        return NULL;
    }

    advance();

    statement->step_statement = parse_assignment_statement();

    if (
        !statement->step_statement ||
        !statement->step_statement->expression ||
        !statement->step_statement->name ||
        strcmp(
            statement->step_statement->name,
            statement->loop_variable
        ) != 0
    )
    {
        parser_error("LOIS: for-loop step must update its loop variable");
        parser_free(statement);
        return NULL;
    }

    skip_newlines();

    if (!word_is("then"))
    {
        parser_error("LOIS: expected 'then' after for-loop header");
        parser_free(statement);
        return NULL;
    }

    advance();

    Statement *body = parse_statement();

    if (!body)
    {
        parser_error("LOIS: expected statement after 'then' in for loop");
        parser_free(statement);
        return NULL;
    }

    statement->body = body;



    Statement *body_tail = body;

    while (1)
    {
        if (current()->type == TOKEN_EOF)
            break;

        if (current()->type == TOKEN_NEWLINE)
            advance();

        /* A blank line ends the for-loop body. */
        if (current()->type == TOKEN_NEWLINE)
            break;

        /* Only an explicit "then" continues the body. */
        if (!word_is("then"))
            break;

        advance();

        Statement *next_body = parse_statement();

        if (!next_body)
        {
            parser_error("LOIS: expected statement after 'then' in for loop");
            parser_free(statement);
            return NULL;
        }


        body_tail->next = next_body;
        body_tail = next_body;
    }

    body_tail->next = NULL;

    return statement;
}



static int repeat_line_ends_with_times(void)
{
    int i = position;

    while (
        i < tokens->count &&
        tokens->tokens[i].type != TOKEN_NEWLINE &&
        tokens->tokens[i].type != TOKEN_EOF
    )
    {
        i++;
    }

    if (i <= position)
        return 0;

    Token *last = &tokens->tokens[i - 1];

    return
        last->type == TOKEN_WORD &&
        strcasecmp(last->text, "times") == 0;
}


static Statement *parse_repeat_block(Statement *statement)
{
    skip_newlines();

    Statement *body = parse_statement();

    if (!body)
    {
        parser_error("LOIS: expected a statement inside repeat block");
        parser_free(statement);
        return NULL;
    }

    statement->body = body;

    Statement *body_tail = body;

    while (body_tail->next)
        body_tail = body_tail->next;

    while (1)
    {
        if (current()->type == TOKEN_NEWLINE)
            skip_newlines();

        if (current()->type == TOKEN_EOF)
        {
            parser_error("LOIS: expected closing count followed by 'times'");
            parser_free(statement);
            return NULL;
        }

        /*
         * The closing line contains a count expression
         * followed by the word "times".
         */
        if (repeat_line_ends_with_times())
        {
            statement->count = parse_expression(0);

            if (!statement->count || !word_is("times"))
            {
                parser_error("LOIS: invalid repeat closing count");
                parser_free(statement);
                return NULL;
            }

            advance();

            if (
                current()->type != TOKEN_NEWLINE &&
                current()->type != TOKEN_EOF
            )
            {
                parser_error("LOIS: unexpected content after repeat count");
                parser_free(statement);
                return NULL;
            }

            if (current()->type == TOKEN_NEWLINE)
                advance();

            return statement;
        }

        if (!word_is("then"))
        {
            parser_error(
                "LOIS: expected 'then' or a closing count followed by 'times'"
            );
            parser_free(statement);
            return NULL;
        }

        advance();

        Statement *next_body = parse_statement();

        if (!next_body)
        {
            parser_error("LOIS: expected statement after 'then' in repeat");
            parser_free(statement);
            return NULL;
        }


        body_tail->next = next_body;

        while (body_tail->next)
            body_tail = body_tail->next;
    }
}


static Statement *parse_repeat_statement(void)
{
    if (!word_is("repeat"))
        return NULL;

    advance();

    Statement *statement = new_statement(STMT_REPEAT);

    /*
     * A newline immediately after "repeat" starts
     * the block-style form.
     */
    if (current()->type == TOKEN_NEWLINE)
        return parse_repeat_block(statement);

    /*
     * Preserve the existing count-then-body syntax.
     */
    statement->count = parse_expression(0);

    if (!statement->count)
    {
        parser_error("LOIS: expected count after 'repeat'");
        parser_free(statement);
        return NULL;
    }

    skip_newlines();

    if (!word_is("then"))
    {
        parser_error("LOIS: expected 'then' after repeat count");
        parser_free(statement);
        return NULL;
    }

    advance();

    Statement *body = parse_single_body();

    if (!body)
    {
        parser_error("LOIS: expected statement after 'then' in repeat");
        parser_free(statement);
        return NULL;
    }

    statement->body = body;
    Statement *body_tail = body;

    while (1)
    {
        if (current()->type == TOKEN_EOF)
            break;

        if (current()->type == TOKEN_NEWLINE)
            advance();

        if (current()->type == TOKEN_NEWLINE)
            break;

        if (!word_is("then"))
            break;

        advance();

        Statement *next_body = parse_single_body();

        if (!next_body)
        {
            parser_error("LOIS: expected statement after 'then' in repeat");
            parser_free(statement);
            return NULL;
        }


        body_tail->next = next_body;

        while (body_tail->next)
            body_tail = body_tail->next;
    }

    body_tail->next = NULL;

    return statement;
}

/* Equation-style definitions: Square(x) = x * x */
static Statement *parse_explicit_function_statement(void)
{
    if (current()->type != TOKEN_WORD ||
        peek(1)->type != TOKEN_LPAREN)
        return NULL;

    int i = position + 2;
    if (i >= tokens->count)
        return NULL;

    if (tokens->tokens[i].type != TOKEN_RPAREN) {
        while (i < tokens->count) {
            if (tokens->tokens[i].type != TOKEN_WORD)
                return NULL;
            i++;
            if (i >= tokens->count)
                return NULL;
            if (tokens->tokens[i].type == TOKEN_RPAREN)
                break;
            if (tokens->tokens[i].type != TOKEN_COMMA)
                return NULL;
            i++;
        }
    }

    if (i >= tokens->count ||
        tokens->tokens[i].type != TOKEN_RPAREN ||
        i + 1 >= tokens->count ||
        tokens->tokens[i + 1].type != TOKEN_ASSIGN)
        return NULL;

    Statement *s = new_statement(STMT_FUNCTION);
    s->name = strdup(current()->text);
    advance();
    advance();

    while (current()->type != TOKEN_RPAREN) {
        if (current()->type != TOKEN_WORD) {
            parser_error("LOIS: expected parameter name");
            parser_free(s);
            return NULL;
        }

        for (int j = 0; j < s->parameter_count; j++) {
            if (strcmp(s->parameters[j], current()->text) == 0) {
                parser_error("LOIS: duplicate function parameter");
                parser_free(s);
                return NULL;
            }
        }

        char **items = realloc(
            s->parameters,
            (size_t)(s->parameter_count + 1) * sizeof(char *)
        );
        if (!items) {
            fprintf(stderr, "LOIS: out of memory\n");
            exit(1);
        }
        s->parameters = items;
        s->parameters[s->parameter_count++] = strdup(current()->text);
        advance();

        if (current()->type == TOKEN_COMMA)
            advance();
        else if (current()->type != TOKEN_RPAREN) {
            parser_error("LOIS: expected ',' or ')' in parameters");
            parser_free(s);
            return NULL;
        }
    }

    advance();
    advance();

    active_function_parameters = s->parameters;
    active_function_parameter_count = s->parameter_count;

    s->expression = parse_expression(0);

    active_function_parameters = NULL;
    active_function_parameter_count = 0;

    if (!s->expression) {
        parser_error("LOIS: expected expression after '='");
        parser_free(s);
        return NULL;
    }

    return s;
}


static int class_header_starts_here(void)
{
    if (word_is("class"))
        return 1;

    return
        current()->type == TOKEN_WORD &&
        peek_word_is(1, "class") &&
        peek_word_is(2, "has");
}

static int class_member_starts_here(void)
{
    if (word_is("end") && peek_word_is(1, "class"))
        return 1;

    if (word_is("method"))
        return 1;

    if (word_is("constructor") && peek(1)->type == TOKEN_ASSIGN)
        return 1;

    if (word_is("attributes") && peek(1)->type == TOKEN_ASSIGN)
        return 1;

    return
        word_is("class") &&
        peek_word_is(1, "attributes") &&
        peek(2)->type == TOKEN_ASSIGN;
}

static int append_oop_name(char ***names, int *count, const char *name)
{
    char **next = realloc(
        *names,
        (size_t)(*count + 1) * sizeof(char *)
    );

    if (!next)
        return 0;

    *names = next;
    (*names)[*count] = strdup(name);

    if (!(*names)[*count])
        return 0;

    (*count)++;
    return 1;
}

static int parse_oop_name_list(char ***names, int *count)
{
    if (current()->type != TOKEN_ASSIGN)
        return 0;

    advance();

    while (1)
    {
        if (current()->type != TOKEN_WORD)
        {
            parser_error("LOIS: expected a name in attribute or parameter list");
            return 0;
        }

        if (!append_oop_name(names, count, current()->text))
        {
            parser_error("LOIS: out of memory in class declaration");
            return 0;
        }

        advance();

        if (current()->type == TOKEN_COMMA)
        {
            advance();
            continue;
        }

        if (
            current()->type == TOKEN_NEWLINE ||
            current()->type == TOKEN_EOF
        )
            return 1;

        parser_error("LOIS: expected ',' or end of line in name list");
        return 0;
    }
}

static int parse_oop_parameters(char ***parameters, int *count)
{
    if (!parse_oop_name_list(parameters, count))
        return 0;

    if (
        *count == 0 ||
        strcasecmp((*parameters)[0], "self") != 0
    )
    {
        parser_error("LOIS: constructors and methods must list 'self' first");
        return 0;
    }

    return 1;
}

static int append_class_attribute(
    Statement *class_statement,
    const char *name,
    Expr *initializer
)
{
    int count = class_statement->class_attribute_count;

    char **names = realloc(
        class_statement->class_attribute_names,
        (size_t)(count + 1) * sizeof(char *)
    );

    if (!names)
        return 0;

    class_statement->class_attribute_names = names;

    Expr **values = realloc(
        class_statement->class_attribute_values,
        (size_t)(count + 1) * sizeof(Expr *)
    );

    if (!values)
        return 0;

    class_statement->class_attribute_values = values;

    names[count] = strdup(name);

    if (!names[count])
        return 0;

    values[count] = initializer;
    class_statement->class_attribute_count++;

    return 1;
}

/*
 * class attributes =
 *
 * The following assignments are shared class attributes.
 * The section ends at the next class declaration member.
 */
static int parse_class_attribute_section(Statement *class_statement)
{
    advance(); /* class */
    advance(); /* attributes */

    if (current()->type != TOKEN_ASSIGN)
    {
        parser_error("LOIS: expected '=' after 'class attributes'");
        return 0;
    }

    advance();

    while (current()->type != TOKEN_EOF)
    {
        skip_newlines();

        if (class_member_starts_here())
            return 1;

        Statement *assignment = parse_assignment_statement();

        if (
            !assignment ||
            assignment->type != STMT_ASSIGN ||
            !assignment->expression ||
            assignment->target
        )
        {
            parser_error("LOIS: expected a class attribute assignment");
            parser_free(assignment);
            return 0;
        }

        if (!append_class_attribute(
                class_statement,
                assignment->name,
                assignment->expression))
        {
            parser_error("LOIS: could not store class attribute");
            parser_free(assignment);
            return 0;
        }

        assignment->expression = NULL;
        parser_free(assignment);

        while (
            current()->type != TOKEN_NEWLINE &&
            current()->type != TOKEN_EOF
        )
            advance();
    }

    return 1;
}

/*
 * Method/constructor body:
 *
 * It ends at the next class member declaration or "end class".
 * Indentation is never consulted.
 */
static Statement *parse_oop_body(char **parameters, int parameter_count)
{
    char **previous_parameters = active_function_parameters;
    int previous_count = active_function_parameter_count;

    active_function_parameters = parameters;
    active_function_parameter_count = parameter_count;

    Statement *head = NULL;
    Statement *tail = NULL;

    while (current()->type != TOKEN_EOF)
    {
        skip_newlines();

        if (
            current()->type == TOKEN_EOF ||
            class_member_starts_here()
        )
            break;

        int statement_line = current()->line;
        int before = position;

        Statement *statement = parse_statement();

        if (!statement)
        {
            if (position == before)
                recover_to_next_line();

            continue;
        }

        if (!head)
            head = statement;
        else
            tail->next = statement;

        tail = statement;

        while (tail->next)
            tail = tail->next;

        /*
         * Some statements, especially multiline if statements,
         * may already have advanced to the next source line.
         */
        if (current()->line == statement_line)
        {
            while (
                current()->type != TOKEN_NEWLINE &&
                current()->type != TOKEN_EOF
            )
                advance();
        }
    }

    active_function_parameters = previous_parameters;
    active_function_parameter_count = previous_count;

    return head;
}

static Statement *parse_parent_constructor(void)
{
    if (!word_is("parent") || !peek_word_is(1, "constructor"))
        return NULL;

    advance();
    advance();

    if (current()->type != TOKEN_ASSIGN)
    {
        parser_error("LOIS: expected '=' after 'parent constructor'");
        return NULL;
    }

    advance();

    Statement *statement = new_statement(STMT_PARENT_CONSTRUCTOR);

    while (
        current()->type != TOKEN_NEWLINE &&
        current()->type != TOKEN_EOF
    )
    {
        Expr *argument = parse_expression(0);

        if (!argument)
        {
            parser_error("LOIS: expected parent constructor argument");
            parser_free(statement);
            return NULL;
        }

        Expr **next = realloc(
            statement->arguments,
            (size_t)(statement->argument_count + 1) * sizeof(Expr *)
        );

        if (!next)
        {
            free_expr(argument);
            fprintf(stderr, "LOIS: out of memory\n");
            exit(1);
        }

        statement->arguments = next;
        statement->arguments[statement->argument_count++] = argument;

        if (current()->type == TOKEN_COMMA)
        {
            advance();
            continue;
        }

        if (
            current()->type == TOKEN_NEWLINE ||
            current()->type == TOKEN_EOF
        )
            break;

        parser_error("LOIS: expected ',' between parent constructor arguments");
        parser_free(statement);
        return NULL;
    }

    return statement;
}

static Statement *parse_class_statement(void)
{
    if (!class_header_starts_here())
        return NULL;

    Statement *class_statement = new_statement(STMT_CLASS);

    if (word_is("class"))
    {
        advance();

        if (current()->type != TOKEN_WORD)
        {
            parser_error("LOIS: expected class name after 'class'");
            parser_free(class_statement);
            return NULL;
        }

        class_statement->name = strdup(current()->text);
        advance();

        if (word_is("from"))
        {
            advance();

            if (current()->type != TOKEN_WORD)
            {
                parser_error("LOIS: expected parent class name after 'from'");
                parser_free(class_statement);
                return NULL;
            }

            class_statement->parent_class = strdup(current()->text);
            advance();
        }

        if (!word_is("has"))
        {
            parser_error("LOIS: expected 'has' after class declaration");
            parser_free(class_statement);
            return NULL;
        }

        advance();
    }
    else
    {
        /* character class has */
        class_statement->name = strdup(current()->text);
        advance();
        advance();
        advance();
    }

    if (!class_statement->name)
    {
        parser_error("LOIS: could not allocate class name");
        parser_free(class_statement);
        return NULL;
    }

    if (
        current()->type != TOKEN_NEWLINE &&
        current()->type != TOKEN_EOF
    )
    {
        parser_error("LOIS: unexpected content after class declaration");
        parser_free(class_statement);
        return NULL;
    }

    skip_newlines();

    int found_end = 0;

    while (current()->type != TOKEN_EOF)
    {
        skip_newlines();

        if (word_is("end") && peek_word_is(1, "class"))
        {
            advance();
            advance();
            found_end = 1;

            while (
                current()->type != TOKEN_NEWLINE &&
                current()->type != TOKEN_EOF
            )
                advance();

            break;
        }

        if (
            word_is("class") &&
            peek_word_is(1, "attributes") &&
            peek(2)->type == TOKEN_ASSIGN
        )
        {
            if (!parse_class_attribute_section(class_statement))
            {
                parser_free(class_statement);
                return NULL;
            }

            continue;
        }

        if (word_is("attributes") && peek(1)->type == TOKEN_ASSIGN)
        {
            advance();

            if (!parse_oop_name_list(
                    &class_statement->attributes,
                    &class_statement->attribute_count))
            {
                parser_free(class_statement);
                return NULL;
            }

            continue;
        }

        if (word_is("constructor") && peek(1)->type == TOKEN_ASSIGN)
        {
            if (class_statement->constructor_parameters)
            {
                parser_error("LOIS: duplicate constructor declaration");
                parser_free(class_statement);
                return NULL;
            }

            advance();

            if (!parse_oop_parameters(
                    &class_statement->constructor_parameters,
                    &class_statement->constructor_parameter_count))
            {
                parser_free(class_statement);
                return NULL;
            }

            class_statement->constructor_body = parse_oop_body(
                class_statement->constructor_parameters,
                class_statement->constructor_parameter_count
            );

            continue;
        }

        if (word_is("method"))
        {
            advance();

            if (current()->type != TOKEN_WORD)
            {
                parser_error("LOIS: expected method name after 'method'");
                parser_free(class_statement);
                return NULL;
            }

            OOPMethod *method = calloc(1, sizeof(OOPMethod));

            if (!method)
            {
                fprintf(stderr, "LOIS: out of memory\n");
                exit(1);
            }

            method->name = strdup(current()->text);
            advance();

            if (!method->name ||
                !parse_oop_parameters(
                    &method->parameters,
                    &method->parameter_count))
            {
                free(method->name);
                for (int i = 0; i < method->parameter_count; i++)
                    free(method->parameters[i]);
                free(method->parameters);
                free(method);
                parser_free(class_statement);
                return NULL;
            }

            method->body = parse_oop_body(
                method->parameters,
                method->parameter_count
            );

            OOPMethod **tail = &class_statement->methods;

            while (*tail)
                tail = &(*tail)->next;

            *tail = method;
            continue;
        }

        parser_error("LOIS: expected attributes, constructor, method, or 'end class'");
        parser_free(class_statement);
        return NULL;
    }

    if (!found_end)
    {
        parser_error("LOIS: class is missing 'end class'");
        parser_free(class_statement);
        return NULL;
    }

    return class_statement;
}


static Statement *parse_statement(void)
{
    skip_newlines();

    if (current()->type == TOKEN_EOF)
        return NULL;

    if (class_header_starts_here())
        return parse_class_statement();

    if (word_is("parent") && peek_word_is(1, "constructor"))
        return parse_parent_constructor();

    Statement *equation_function =
        parse_explicit_function_statement();
    if (equation_function)
        return equation_function;

    if (word_is("add"))
        return parse_add_statement();

    if (word_is("join"))
    {
        advance(); /* join */

        if (!word_is("output"))
        {
            parser_error("LOIS: expected output after 'join'");
            return NULL;
        }

        Statement *joined = parse_output_statement();
        if (joined)
            joined->join_previous = 1;

        return joined;
    }

    if (word_is("output"))
        return parse_output_statement();

    if (word_is("input"))
        return parse_input_statement();

    if (word_is("if"))
        return parse_if_statement();

    if (word_is("while"))
        return parse_while_statement();

    if (word_is("for"))
        return parse_for_statement();

    if (word_is("repeat"))
        return parse_repeat_statement();

    if (word_is("stop"))
        return parse_loop_control_statement(STMT_STOP);

    if (word_is("skip"))
        return parse_loop_control_statement(STMT_SKIP);

    if (word_is("return"))
        return parse_return_statement();

    if (
        word_is("function") &&
        (
            peek_word_is(1, "is") ||
            peek(1)->type == TOKEN_ASSIGN
        )
    )
        return parse_function_call_statement();



    /*
     * Branch keywords are only valid as part of an if-chain.
     * Do not let orphan branches fall through as assignments.
     */
    if (word_is("else"))
    {
        parser_error("LOIS: 'else' must belong to an if statement");
        while (
            current()->type != TOKEN_NEWLINE &&
            current()->type != TOKEN_EOF
        )
            advance();
        return NULL;
    }

    if (word_is("but") && peek_word_is(1, "if"))
    {
        parser_error("LOIS: 'but if' must belong to an if statement");
        while (
            current()->type != TOKEN_NEWLINE &&
            current()->type != TOKEN_EOF
        )
            advance();
        return NULL;
    }

    /*
     * Standalone method call:
     *
     *     target.take_damage(amount)
     *
     * Member assignments still fall through to the
     * ordinary assignment parser.
     */
    if (
        current()->type == TOKEN_WORD &&
        peek(1)->type == TOKEN_DOT
    )
    {
        int saved_position = position;
        Expr *call = parse_postfix();

        if (
            call &&
            call->type == EXPR_METHOD_CALL &&
            (
                current()->type == TOKEN_NEWLINE ||
                current()->type == TOKEN_EOF
            )
        )
        {
            Statement *statement = new_statement(STMT_METHOD_CALL);
            statement->expression = call;
            return statement;
        }

        free_expr(call);
        position = saved_position;
    }

    if (current()->type == TOKEN_WORD)
        return parse_assignment_statement();

    advance();

    return NULL;
}

static void recover_to_next_line(void)
{
    while (
        current()->type != TOKEN_NEWLINE &&
        current()->type != TOKEN_EOF
    )
    {
        advance();
    }

    if (current()->type == TOKEN_NEWLINE)
        advance();
}

Statement *parser_parse(TokenList *token_list)
{
    parser_error_count = 0;
    tokens = token_list;
    position = 0;

    Statement *head = NULL;
    Statement *tail = NULL;
    Statement *previous_tail = NULL;

    Statement *chain_start = NULL;
    Statement *chain_previous = NULL;

    while (current()->type != TOKEN_EOF)
    {
        skip_newlines();

        if (current()->type == TOKEN_EOF)
            break;

        if (word_is("then"))
        {
            advance();

            if (word_is("repeat"))
            {
                advance();

                if (!tail)
                {
                    fprintf(stderr,
                            "LOIS: 'then repeat' needs a preceding statement\n");
                    recover_to_next_line();
                    chain_start = NULL;
                    chain_previous = NULL;
                    continue;
                }

                if (!chain_start)
                {
                    chain_start = tail;
                    chain_previous = previous_tail;
                }

                Statement *repeat = new_statement(STMT_REPEAT);
                repeat->count = parse_expression(0);

                if (!repeat->count)
                {
                    fprintf(stderr,
                            "LOIS: expected count after 'then repeat'\n");
                    parser_free(repeat);
                    recover_to_next_line();
                    chain_start = NULL;
                    chain_previous = NULL;
                    continue;
                }

                Statement *body_tail = tail;

                while (current()->type != TOKEN_NEWLINE &&
                       current()->type != TOKEN_EOF)
                    advance();

                if (current()->type == TOKEN_NEWLINE)
                    advance();

                body_tail->next = NULL;
                repeat->body = chain_start;
                repeat->repeat_additional = 1;

                if (chain_previous)
                    chain_previous->next = repeat;
                else
                    head = repeat;

                repeat->next = NULL;
                previous_tail = chain_previous;
                tail = repeat;

                chain_start = NULL;
                chain_previous = NULL;
                continue;
            }

            if (!tail)
            {
                fprintf(stderr,
                        "LOIS: 'then' needs a preceding statement\n");
                recover_to_next_line();
                continue;
            }

            if (!chain_start)
            {
                chain_start = tail;
                chain_previous = previous_tail;
            }

            int start_position = position;
            Statement *statement = parse_statement();

            if (!statement)
            {
                if (current()->type != TOKEN_EOF &&
                    position == start_position)
                    recover_to_next_line();
                continue;
            }

            if (statement->join_previous)
            {
                if (tail->type == STMT_OUTPUT)
                    tail->suppress_newline = 1;
                else
                    parser_error(
                        "LOIS: 'join output' must follow an output statement"
                    );
            }

            tail->next = statement;
            previous_tail = tail;
            tail = statement;

            while (tail->next)
            {
                tail = tail->next;
            }

            continue;
        }

        chain_start = NULL;
        chain_previous = NULL;

        int start_position = position;
        Statement *statement = parse_statement();

        if (!statement)
        {
            if (current()->type != TOKEN_EOF &&
                position == start_position)
                recover_to_next_line();
            continue;
        }

        if (statement->join_previous)
        {
            if (tail && tail->type == STMT_OUTPUT)
                tail->suppress_newline = 1;
            else
                parser_error(
                    "LOIS: 'join output' must follow an output statement"
                );
        }

        if (!head)
        {
            head = statement;
            tail = statement;
        }
        else
        {
            tail->next = statement;
            previous_tail = tail;
            tail = statement;
        }

        while (tail->next)
        {
            previous_tail = tail;
            tail = tail->next;
        }
    }

    return head;
}

static void free_expr(Expr *expr)
{
    if (!expr)
        return;

    free_expr(expr->left);
    free_expr(expr->right);

    if (
        expr->type == EXPR_CALL ||
        expr->type == EXPR_METHOD_CALL
    )
    {
        free(expr->call_name);

        for (int i = 0; i < expr->call_argument_count; i++)
            free_expr(expr->call_arguments[i]);

        free(expr->call_arguments);
    }

    free(expr->text);
    if (expr->type == EXPR_COMPARE_CHAIN)
    {
        for (int i = 0; i < expr->chain_count; i++)
            free_expr(expr->chain_operands[i]);

        free(expr->chain_operands);
        free(expr->chain_operators);
    }

    free(expr);
}

void parser_free(Statement *statement)
{
    while (statement)
    {
        Statement *next =
            statement->next;

        free(statement->name);
        free(statement->extra);
        free(statement->loop_variable);

        for (int i = 0; i < statement->parameter_count; i++)
            free(statement->parameters[i]);
        free(statement->parameters);

        for (int i = 0; i < statement->argument_count; i++)
            free_expr(statement->arguments[i]);
        free(statement->arguments);

        free_expr(statement->expression);
        free_expr(statement->condition);
        free_expr(statement->count);
        free_expr(statement->start);
        free_expr(statement->finish);
        free_expr(statement->target);

        parser_free(statement->step_statement);
        parser_free(statement->body);
        parser_free(statement->else_body);

        free(statement);

        statement = next;
    }
}
