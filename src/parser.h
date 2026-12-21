#ifndef LOIS_PARSER_H
#define LOIS_PARSER_H

#include "lexer.h"

typedef enum
{
    EXPR_LITERAL,
    EXPR_NUMBER,
    EXPR_BOOLEAN,
    EXPR_VARIABLE,
    EXPR_SET,
    EXPR_BINARY,
    EXPR_UNARY,
    EXPR_CALL,
    EXPR_INDEX,
    EXPR_MEMBER,
    EXPR_METHOD_CALL,
    EXPR_CONDITIONAL,
    EXPR_COMPARE_CHAIN
} ExprType;

typedef struct Expr Expr;

struct Expr
{
    ExprType type;

    int line;

    char *text;
    double number;

    TokenType operator;

    Expr *left;
    Expr *right;

    /* Conditional expression */
    Expr *condition;

    char *call_name;
    Expr **call_arguments;
    int call_argument_count;

    /* Chained comparisons: a < b <= c */
    Expr **chain_operands;
    TokenType *chain_operators;
    int chain_count;

};

typedef enum
{
    STMT_ADD,
    STMT_ASSIGN,
    STMT_INPUT,
    STMT_OUTPUT,
    STMT_IF,
    STMT_WHILE,
    STMT_FOR,
    STMT_REPEAT,
    STMT_FUNCTION,
    STMT_FUNCTION_CALL,
    STMT_CLASS,
    STMT_PARENT_CONSTRUCTOR,
    STMT_METHOD_CALL,
    STMT_SET_ADD,
    STMT_RETURN,
    STMT_STOP,
    STMT_SKIP
} StatementType;

typedef enum
{
    IF_CHAIN_NONE = 0,
    IF_CHAIN_ELSE_IF,
    IF_CHAIN_BUT_IF,
    IF_CHAIN_ELSE
} IfChainKind;

typedef struct Statement Statement;
typedef struct OOPMethod OOPMethod;

struct OOPMethod
{
    char *name;
    char **parameters;
    int parameter_count;
    Statement *body;
    OOPMethod *next;
};

struct Statement
{
    StatementType type;

    char *name;
    char *extra;

    /* Native class declarations. */
    char *parent_class;

    char **attributes;
    int attribute_count;

    char **class_attribute_names;
    Expr **class_attribute_values;
    int class_attribute_count;

    char **constructor_parameters;
    int constructor_parameter_count;
    Statement *constructor_body;

    OOPMethod *methods;

    /* for-loop variable */
    char *loop_variable;

    char **parameters;
    int parameter_count;

    Expr **arguments;
    int argument_count;

    Expr *expression;
    Expr *condition;
    Expr *count;
    int repeat_additional;
    int suppress_newline;
    int join_previous;

    /* Explicit for-loop range and increment */
    Expr *start;
    Expr *finish;
    int for_condition;
    Statement *step_statement;

    /* Assignment/input destination, including set indexing */
    Expr *target;

    Statement *body;
    Statement *else_body;

    int else_body_kind;

    Statement *next;
};

Statement *parser_parse(TokenList *tokens);
int parser_had_error(void);

void parser_free(Statement *statement);

#endif
