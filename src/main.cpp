#include "includes.hpp"

#include "base/base_inc.cpp"
#include "os_core/os_core_inc.cpp"

enum P_TokenType : U32
{
    P_TokenType_None = 0,
    P_TokenType_Int = (1 << 0),
    P_TokenType_Float = (1 << 1),
    P_TokenType_String = (1 << 2),
    P_TokenType_Newline = (1 << 3),
    P_TokenType_EndOfFile = (1 << 4),
    P_TokenType_ParenOpen = (1 << 5),
    P_TokenType_ParenClose = (1 << 6),
    P_TokenType_Plus = (1 << 7),
    P_TokenType_Minus = (1 << 8),
    P_TokenType_Star = (1 << 9),
    P_TokenType_Slash = (1 << 10),
    P_TokenType_EOF = (1 << 11),
    P_TokenType_Count = (1 << 12)
};

enum P_TokenGroup : U32
{
    P_TokenGroup_Number = P_TokenType_Int | P_TokenType_Float,
};

#define P_TokenStr(type) #type

struct P_Token
{
    P_TokenType type;
    Rng1U64 rng;
};

struct P_TokenChunkNode
{
    P_TokenChunkNode* next;
    P_Token* tokens;
    U64 count;
    U64 cap;
};

struct P_TokenChunkList
{
    P_TokenChunkNode* first;
    P_TokenChunkNode* last;
    U64 total_token_count;
};

enum P_OpType
{
    P_OpType_Node,
    P_OpType_Add,
    P_OpType_Mul,
};

struct P_Node
{
    P_Node* next;
    P_Node* prev;
    P_Node* first;
    P_Node* last;
    P_Node* parent;
};

enum P_ExprType : U32
{
    P_ExprType_None = 0,
    P_ExprType_Add = (1 << 0),
    P_ExprType_Mult = (1 << 1),
    P_ExprType_Unary = (1 << 2),
    P_ExprType_Int = (1 << 3),
    P_ExprType_Float = (1 << 4), // floats are always double
};

enum P_ExprTypeGroup : U32
{
    P_ExprTypeGroup_None = 0,
    P_ExprTypeGroup_Primary = P_ExprType_Int | P_ExprType_Float,
    P_ExprTypeGroup_Binary = P_ExprType_Mult | P_ExprType_Add,
    P_ExprTypeGroup_Unary = P_ExprType_Unary
};

struct P_Expr;
struct P_ExprBinary
{
    P_Expr* left;
    P_Expr* right;
};

struct P_ExprNumber
{
    F64 value;
};

struct P_ExprUnary
{
    P_Expr* expr;
};

struct P_Expr
{
    P_Token op;
    P_ExprType type;
    union
    {
        P_ExprBinary binary_expr;
        P_ExprNumber number_expr;
        P_ExprUnary unary_expr;
    };
};

struct P_ExprNode
{
    P_ExprNode* next;
    P_Expr expr;
};

struct P_ParseState
{
    Arena* arena;
    String8 text;
    Buffer<P_Token> tok_buf;
    P_Token* cur_tok;
    U64 cur_tok_idx;
};

static void
P_TokenChunkListAdd(Arena* arena, P_TokenChunkList* list, U64 cap, P_Token* token)
{
    P_TokenChunkNode* chunk = list->last;
    if (chunk == 0 || chunk->count >= chunk->cap)
    {
        chunk = push_struct(arena, P_TokenChunkNode);
        SLLQueuePush(list->first, list->last, chunk);
        chunk->tokens = push_array(arena, P_Token, cap);
        chunk->cap = cap;
    }
    chunk->tokens[chunk->count++] = *token;
    list->total_token_count += 1;
}

static Buffer<P_Token>
P_BufferFromTokenChunkList(Arena* arena, P_TokenChunkList* list)
{
    Buffer<P_Token> buffer = buffer_alloc<P_Token>(arena, list->total_token_count);
    U64 offset = 0;
    for (P_TokenChunkNode* node = list->first; node != 0; node = node->next)
    {
        U64 token_byte_count = node->count * sizeof(P_Token);
        MemoryCopy(buffer.data + offset, node->tokens, token_byte_count);
        offset += token_byte_count;
    }
    return buffer;
}

static const char*
p_token_type_str_get(P_TokenType type)
{
    const char* token_str;
    switch (type)
    {
        case P_TokenType_Int: token_str = "INT"; break;
        case P_TokenType_Float: token_str = "FLOAT"; break;
        case P_TokenType_String: token_str = "STRING"; break;
        case P_TokenType_Newline: token_str = "NEWLINE"; break;
        case P_TokenType_Minus: token_str = "MINUS"; break;
        case P_TokenType_Plus: token_str = "PLUS"; break;
        case P_TokenType_Star: token_str = "STAR"; break;
        case P_TokenType_Slash: token_str = "SLASH"; break;
        case P_TokenType_ParenOpen: token_str = "PAREN_OPEN"; break;
        case P_TokenType_ParenClose: token_str = "PAREN_CLOSE"; break;
        case P_TokenType_EndOfFile: token_str = "EOF"; break;
        default: token_str = "UNKNOWN"; break;
    }
    return token_str;
}

static void
p_token_print(P_TokenType type)
{
    const char* token_str = p_token_type_str_get(type);
    printf("%s\n", token_str);
}

static void
p_token_buffer_print(Buffer<P_Token> tokens)
{
    for (P_Token& cur_tok : tokens)
    {
        const char* token_str = p_token_type_str_get(cur_tok.type);

        printf("%s\n", token_str);
    }
}

static Buffer<P_Token>
p_tokenize(Arena* arena, String8 text)
{
    U8* ch_text_start = text.str;
    U8* tok_start = ch_text_start;
    U8* ch = tok_start;
    P_TokenChunkList token_list = {};
    for (; *ch != 0; tok_start = ch)
    {
        P_Token token = {};

        while (*ch == ' ' || *ch == '\r')
        {
            tok_start += 1;
            ch += 1;
        }

        if (*ch == '\n')
        {
            token.type = P_TokenType_Newline;
            ch += 1;
        }

        if (token.type == 0 && *ch >= '0' && *ch <= '9')
        {
            do
            {
                ch += 1;
            } while (*ch >= '0' && *ch <= '9');
            token.type = P_TokenType_Int;

            if (*ch == '.')
            {
                do
                {
                    ch += 1;
                } while (*ch >= '0' && *ch <= '9');
                token.type = P_TokenType_Float;
            }
        }

        if ((token.type == 0 || ((U32)token.type & (U32)P_TokenGroup_Number)) && *ch >= 'a' &&
                *ch <= 'z' ||
            *ch >= 'A' && *ch <= 'Z' || *ch == '_')
        {
            ch += 1;
            token.type = P_TokenType_String;
        }

        if (token.type == 0 && *ch == '(')
        {
            token.type = P_TokenType_ParenOpen;
            ch += 1;
        }

        if (token.type == 0 && *ch == ')')
        {
            token.type = P_TokenType_ParenClose;
            ch += 1;
        }

        if (token.type == 0 && *ch == '*')
        {
            token.type = P_TokenType_Star;
            ch += 1;
        }

        if (token.type == 0 && *ch == '/')
        {
            token.type = P_TokenType_Slash;
            ch += 1;
        }

        if (token.type == 0 && *ch == '+')
        {
            token.type = P_TokenType_Plus;
            ch += 1;
        }

        if (token.type == 0 && *ch == '-')
        {
            token.type = P_TokenType_Minus;
            ch += 1;
        }

        if (*ch != 0)
        {
            assert(token.type != 0);
            token.rng = {(U64)(tok_start - ch_text_start), (U64)(ch - ch_text_start)};
            P_TokenChunkListAdd(arena, &token_list, 4096, &token);
        }
    }

    Buffer<P_Token> token_buf = P_BufferFromTokenChunkList(arena, &token_list);
    return token_buf;
}

static P_Token*
p_token_advance(P_ParseState* p_state)
{
    P_Token* cur_tok = p_state->cur_tok;
    if (p_state->cur_tok_idx + 1 < p_state->tok_buf.size)
    {
        p_state->cur_tok_idx += 1;
        p_state->cur_tok = p_state->tok_buf.data + p_state->cur_tok_idx;
    }
    return cur_tok;
}

static P_Token*
p_token_cur(P_ParseState* p_state)
{
    return p_state->tok_buf.data + p_state->cur_tok_idx;
}

static P_Expr*
p_expr_stack_add(Arena* arena, P_ExprNode** expr_stack)
{
    P_ExprNode* expr_node = push_struct(arena, P_ExprNode);
    expr_node->expr = {.type = P_ExprType_Add};
    SLLStackPush(*expr_stack, expr_node);
    return &expr_node->expr;
}

static F64
p_tok_val_get(P_ParseState* parse_state, P_Token* tok)
{
    ScratchScope scratch = ScratchScope(0, 0);

    String8 v_str = str8_substr(parse_state->text, tok->rng);
    F64 v = f64_from_str8(v_str);
    return v;
}

static B8
p_tok_type_eq(P_ParseState* p_state, P_TokenType type)
{
    return p_state->cur_tok->type & type;
}

static B8
p_tok_part_of_group(P_ParseState* p_state, P_TokenGroup group)
{
    return (U32)p_state->cur_tok->type & (U32)group;
}

static P_Expr*
p_unary_parse(P_ParseState* p_state)
{
    P_Expr* expr = {};
    if (p_state->cur_tok->type == P_TokenType_Minus || p_state->cur_tok->type == P_TokenType_Plus)
    {
        P_Token* op = p_token_advance(p_state);
        P_Expr* unary_expr = p_unary_parse(p_state);

        expr = push_struct(p_state->arena, P_Expr);
        expr->op = *op;
        expr->type = P_ExprType_Unary;
        expr->unary_expr.expr = unary_expr;
    }
    else if (p_tok_part_of_group(p_state, P_TokenGroup_Number))
    {
        P_ExprType expr_type = P_ExprType_None;
        if (p_state->cur_tok->type == P_TokenType_Float)
        {
            expr_type = P_ExprType_Float;
        }
        else if (p_state->cur_tok->type == P_TokenType_Int)
        {
            expr_type = P_ExprType_Int;
        }
        else
        {
            exit_with_error("Expected Number");
        }

        P_Token* op = p_token_advance(p_state);
        expr = push_struct(p_state->arena, P_Expr);
        expr->op = *op;
        expr->type = expr_type;
        expr->number_expr.value = p_tok_val_get(p_state, op);
    }

    return expr;
}

static P_Expr*
p_mult_parse(P_ParseState* p_state)
{
    P_Expr* expr = p_unary_parse(p_state);

    for (; p_tok_type_eq(p_state, P_TokenType_EOF) == false;)
    {
        if (p_state->cur_tok->type != P_TokenType_Star &&
            p_state->cur_tok->type != P_TokenType_Slash)
        {
            break;
        }
        P_Token* op = p_token_advance(p_state);
        P_Expr* rs_expr = p_unary_parse(p_state);

        P_Expr* ls_expr = expr;
        expr = push_struct(p_state->arena, P_Expr);
        expr->type = P_ExprType_Mult;
        expr->op = *op;
        expr->binary_expr.left = ls_expr;
        expr->binary_expr.right = rs_expr;
    }
    return expr;
}

static P_Expr*
p_expr_addition(P_ParseState* p_state)
{
    P_Expr* expr = p_mult_parse(p_state);

    for (; p_tok_type_eq(p_state, P_TokenType_EndOfFile) == false;)
    {
        if (p_tok_type_eq(p_state, P_TokenType_Minus) == false &&
            p_tok_type_eq(p_state, P_TokenType_Plus) == false)
        {
            break;
        }
        P_Token* op = p_state->cur_tok;
        p_token_advance(p_state);

        P_Expr* rs_expr = p_mult_parse(p_state);

        P_Expr* ls_expr = expr;
        expr = push_struct(p_state->arena, P_Expr);
        expr->type = P_ExprType_Add;
        expr->op = *op;
        expr->binary_expr.left = ls_expr;
        expr->binary_expr.right = rs_expr;
        expr = expr;
    }

    return expr;
};

static P_ParseState*
p_parse_state_create(String8 text, Buffer<P_Token> tok_buf)
{
    Arena* arena = arena_alloc();
    P_ParseState* state = push_struct(arena, P_ParseState);
    state->text = text;
    state->arena = arena;
    state->tok_buf = tok_buf;

    if (state->tok_buf.size > 0)
    {
        state->cur_tok = tok_buf.data;
    }

    return state;
}

static void
p_expr_print(P_Expr* expr, U32 indent)
{
    for (U32 i = 0; i < indent; i++)
        printf("  ");

    if ((U32)expr->type & (U32)P_ExprTypeGroup_Binary)
    {
        p_token_print(expr->op.type);
        p_expr_print(expr->binary_expr.left, indent + 1);
        p_expr_print(expr->binary_expr.right, indent + 1);
    }
    else if ((U32)expr->type & (U32)P_ExprTypeGroup_Unary)
    {
        p_token_print(expr->op.type);
        p_expr_print(expr->unary_expr.expr, indent + 1);
    }
    else if ((U32)expr->type & (U32)P_ExprTypeGroup_Primary)
    {
        printf("%f\n", expr->number_expr.value);
    }
    else
    {
        exit_with_error("Expr does not belong to a group and cannot be printed");
    }
}

static void
p_parse(String8 text, Buffer<P_Token> tokens)
{
    ScratchScope scratch = ScratchScope(0, 0);
    P_ParseState* p_state = p_parse_state_create(text, tokens);

    P_Expr* expr = p_expr_addition(p_state);

    p_expr_print(expr, 0);
}

void
App()
{
    ScratchScope scratch = ScratchScope(0, 0);
    String8 file_path = S("../main.pinky");
    OS_Handle file = os_file_open(OS_AccessFlag_Read, file_path);
    FileProperties file_props = os_properties_from_file(file);
    String8 text = {};
    text.size = file_props.size;
    text.str = push_array_no_zero(scratch.arena, U8, file_props.size + 1);
    text.str[text.size] = 0;

    U64 bytes_read = os_file_read(file, {0, file_props.size}, text.str);
    printf("bytes read: %llu\n. file size: %llu\n", bytes_read, file_props.size);
    assert(bytes_read == file_props.size);

    Buffer<P_Token> token_buf = p_tokenize(scratch.arena, text);
    // p_token_buffer_print(token_buf);
    p_parse(text, token_buf);
}
