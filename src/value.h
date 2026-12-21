#ifndef LOIS_VALUE_H
#define LOIS_VALUE_H

typedef enum
{
    VALUE_STRING,
    VALUE_NUMBER,
    VALUE_BOOL,
    VALUE_SET,
    VALUE_OBJECT,
    VALUE_NONE
} ValueType;

typedef struct Value Value;
typedef struct ValueObject ValueObject;
typedef struct ValueObjectMember ValueObjectMember;

typedef struct
{
    Value *items;
    int count;
    int capacity;
} ValueSet;

struct Value
{
    ValueType type;

    char *string;
    double number;
    int is_radians;

    ValueSet set;
    ValueObject *object;
};

struct ValueObjectMember
{
    char *name;
    Value value;
};

struct ValueObject
{
    char *class_name;

    ValueObjectMember *members;
    int member_count;
    int member_capacity;

    ValueObject *next;
};

Value value_string(const char *text);
int value_string_try(const char *text, Value *out);
Value value_number(double number);
Value value_bool(int boolean);
Value value_set(void);
Value value_object(ValueObject *object);
Value value_none(void);

ValueObject *value_object_create(const char *class_name);
Value *value_object_get(ValueObject *object, const char *name);

/*
 * value_object_set transfers ownership of *item into the object.
 * On success, *item becomes VALUE_NONE. On failure, it is unchanged.
 */
int value_object_set(ValueObject *object, const char *name, Value *item);

/* Objects are arena-owned and remain alive until this is called. */
void value_objects_free(void);

int value_set_add(Value *set, Value *item);
Value *value_set_get(Value *set, int index);

int value_copy_try(const Value *source, Value *out);
Value value_copy(const Value *value);
void value_free(Value *value);

#endif
