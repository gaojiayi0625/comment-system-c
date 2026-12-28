/*
 * 作业2：树结构应用 —— 简易评论系统（纯 C99 实现）
 *
 * 存储结构：树的孩子兄弟表示法（firstChild = 第一个子回复，nextSibling = 下一个同级回复）
 * 辅助索引：动态数组 index[id] -> CommentNode*，实现按编号 O(1) 定位
 * 零第三方依赖，仅使用 C 标准库；支持 JSON 之外的纯文本持久化与完整内存释放。
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_AUTHOR      40
#define MAX_CONTENT     1000
#define MAX_TIME        32
#define MAX_LINE        8192
#define MAX_IDS         4096
#define DEFAULT_DATA    "data/comments.txt"

typedef struct CommentNode {
    int id;
    int parentId;                 /* 顶层评论为 0 */
    int order;                    /* 同级回复中的顺序号 */
    char author[MAX_AUTHOR + 1];
    char content[MAX_CONTENT + 1];
    char createdAt[MAX_TIME + 1];
    int likes;
    struct CommentNode *firstChild;
    struct CommentNode *nextSibling;
} CommentNode;

typedef struct CommentTree {
    CommentNode *root;            /* 虚拟根结点，id = 0 */
    CommentNode **index;          /* index[id] 指向结点，已删除位置为 NULL */
    int capacity;
    int nextId;
    int count;                    /* 有效评论数（不含虚拟根） */
} CommentTree;

/* ==================== 内部工具 ==================== */

static void now_string(char *buf, size_t cap)
{
    time_t t = time(NULL);
    struct tm *tm_ptr = localtime(&t);
    if (tm_ptr) strftime(buf, cap, "%Y-%m-%d %H:%M:%S", tm_ptr);
    else snprintf(buf, cap, "1970-01-01 00:00:00");
}

static int valid_text(const char *s, int maxLen)
{
    int i;
    if (!s || s[0] == '\0') return 0;
    for (i = 0; s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        if (i >= maxLen) return 0;
        if (c < 0x20 && c != '\n' && c != '\r' && c != '\t') return 0;
    }
    return 1;
}

static int ensure_index(CommentTree *t, int id)
{
    int cap, i;
    CommentNode **p;
    if (id < 0) return 0;
    if (id < t->capacity) return 1;
    cap = t->capacity > 0 ? t->capacity : 16;
    while (cap <= id) {
        if (cap > 1000000000) return 0;
        cap *= 2;
    }
    p = (CommentNode **)realloc(t->index, (size_t)cap * sizeof(CommentNode *));
    if (!p) return 0;
    for (i = t->capacity; i < cap; i++) p[i] = NULL;
    t->index = p;
    t->capacity = cap;
    return 1;
}

static int free_subtree_indexed(CommentTree *t, CommentNode *node)
{
    int left = 0, right = 0;
    if (!node) return 0;
    left = free_subtree_indexed(t, node->firstChild);
    right = free_subtree_indexed(t, node->nextSibling);
    if (node->id > 0 && node->id < t->capacity) t->index[node->id] = NULL;
    free(node);
    return 1 + left + right;
}

static int children_chain_size(const CommentNode *head)
{
    int n = 0;
    while (head) { n++; head = head->nextSibling; }
    return n;
}

static void refresh_order(CommentNode *parent)
{
    int order = 0;
    CommentNode *c;
    for (c = parent->firstChild; c; c = c->nextSibling) c->order = order++;
}

/* ==================== 树的基本操作 ==================== */

void ct_init(CommentTree *t)
{
    t->root = (CommentNode *)calloc(1, sizeof(CommentNode));
    t->capacity = 16;
    t->index = (CommentNode **)calloc((size_t)t->capacity, sizeof(CommentNode *));
    t->nextId = 1;
    t->count = 0;
    if (t->root && t->index) t->index[0] = t->root;
}

void ct_destroy(CommentTree *t)
{
    if (!t) return;
    if (t->root) free_subtree_indexed(t, t->root->firstChild);
    free(t->root);
    free(t->index);
    t->root = NULL;
    t->index = NULL;
    t->capacity = 0;
    t->count = 0;
}

CommentNode *ct_find(const CommentTree *t, int id)
{
    if (!t || !t->index || id < 0 || id >= t->capacity) return NULL;
    return t->index[id];
}

static int insert_child(CommentTree *t, CommentNode *parent,
                        const char *author, const char *content)
{
    CommentNode *node, *cur;
    int id;
    if (!t || !t->root || !parent) return -1;
    if (!valid_text(author, MAX_AUTHOR) || !valid_text(content, MAX_CONTENT)) return -1;
    id = t->nextId;
    if (!ensure_index(t, id)) return -1;

    node = (CommentNode *)calloc(1, sizeof(CommentNode));
    if (!node) return -1;
    node->id = id;
    node->parentId = parent->id;
    node->order = children_chain_size(parent->firstChild);
    snprintf(node->author, sizeof(node->author), "%s", author);
    snprintf(node->content, sizeof(node->content), "%s", content);
    now_string(node->createdAt, sizeof(node->createdAt));
    node->likes = 0;

    if (!parent->firstChild) {
        parent->firstChild = node;
    } else {
        cur = parent->firstChild;
        while (cur->nextSibling) cur = cur->nextSibling;
        cur->nextSibling = node;
    }
    t->index[id] = node;
    t->nextId++;
    t->count++;
    return id;
}

int ct_post(CommentTree *t, const char *author, const char *content)
{
    return insert_child(t, t->root, author, content);
}

int ct_reply(CommentTree *t, int parentId, const char *author, const char *content)
{
    CommentNode *parent = ct_find(t, parentId);
    return insert_child(t, parent, author, content);
}

int ct_remove(CommentTree *t, int id, int cascade)
{
    CommentNode *target, *parent, **link, *head, *tail, *c;
    if (id <= 0) return 0;
    target = ct_find(t, id);
    if (!target) return 0;
    parent = ct_find(t, target->parentId);
    if (!parent) return 0;

    link = &parent->firstChild;
    while (*link && *link != target) link = &(*link)->nextSibling;
    if (!*link) return 0;
    *link = target->nextSibling;     /* 摘下 target */
    target->nextSibling = NULL;

    if (cascade) {
        t->count -= free_subtree_indexed(t, target);
    } else {
        head = target->firstChild;
        if (head) {
            tail = head;
            for (c = head; c; c = c->nextSibling) {
                c->parentId = parent->id;
                tail = c;
            }
            tail->nextSibling = *link;   /* 接到原位置之前 */
            *link = head;
            refresh_order(parent);
        }
        t->index[id] = NULL;
        free(target);
        t->count--;
    }
    return 1;
}

int ct_edit(CommentTree *t, int id, const char *content)
{
    CommentNode *node;
    if (id <= 0) return 0;
    node = ct_find(t, id);
    if (!node || !valid_text(content, MAX_CONTENT)) return 0;
    snprintf(node->content, sizeof(node->content), "%s", content);
    return 1;
}

int ct_like(CommentTree *t, int id, int delta)
{
    CommentNode *node;
    if (id <= 0) return 0;
    node = ct_find(t, id);
    if (!node || delta == 0) return 0;
    node->likes += delta;
    if (node->likes < 0) node->likes = 0;
    return 1;
}

/* ==================== 树结构与遍历查询 ==================== */

int ct_children_of(const CommentTree *t, int id, int *out, int max)
{
    int n = 0;
    const CommentNode *c;
    if (!ct_find(t, id)) return 0;
    for (c = ct_find(t, id)->firstChild; c && n < max; c = c->nextSibling) out[n++] = c->id;
    return n;
}

int ct_siblings_of(const CommentTree *t, int id, int *out, int max)
{
    int n = 0;
    const CommentNode *node = ct_find(t, id), *parent, *c;
    if (!node) return 0;
    parent = ct_find(t, node->parentId);
    if (!parent) return 0;
    for (c = parent->firstChild; c && n < max; c = c->nextSibling) {
        if (c->id != id) out[n++] = c->id;
    }
    return n;
}

int ct_path_to_root(const CommentTree *t, int id, int *out, int max)
{
    int n = 0, i;
    const CommentNode *cur = ct_find(t, id);
    while (cur && cur->id != 0 && n < max) {
        out[n++] = cur->id;
        cur = ct_find(t, cur->parentId);
    }
    if (cur && cur->id == 0 && n < max) out[n++] = 0;
    /* 翻转为 0 -> ... -> id */
    for (i = 0; i < n / 2; i++) {
        int tmp = out[i];
        out[i] = out[n - 1 - i];
        out[n - 1 - i] = tmp;
    }
    return n;
}

int ct_ancestors_of(const CommentTree *t, int id, int *out, int max)
{
    int path[MAX_IDS];
    int n = ct_path_to_root(t, id, path, MAX_IDS);
    int i, k = 0;
    for (i = 1; i < n - 1 && k < max; i++) out[k++] = path[i];
    return k;
}

static int collect_descendants(const CommentTree *t, const CommentNode *node,
                               int *out, int max, int *count)
{
    const CommentNode *c;
    for (c = node->firstChild; c; c = c->nextSibling) {
        if (*count < max) out[(*count)++] = c->id;
        collect_descendants(t, c, out, max, count);
    }
    return *count;
}

int ct_descendants_of(const CommentTree *t, int id, int *out, int max)
{
    const CommentNode *node = ct_find(t, id);
    int count = 0;
    if (!node) return 0;
    return collect_descendants(t, node, out, max, &count);
}

int ct_depth_of(const CommentTree *t, int id)
{
    int depth = 0;
    const CommentNode *cur = ct_find(t, id);
    if (!cur) return -1;
    while (cur && cur->id != 0) {
        depth++;
        cur = ct_find(t, cur->parentId);
    }
    return depth;
}

int ct_width_at_level(const CommentTree *t, int level)
{
    const CommentNode **cur, **next;
    int i, len, n;
    if (level < 1 || !t || !t->root) return 0;
    len = children_chain_size(t->root->firstChild);
    cur = (const CommentNode **)calloc((size_t)(len > 0 ? len : 1), sizeof(*cur));
    if (!cur) return 0;
    n = 0;
    {
        const CommentNode *c = t->root->firstChild;
        while (c) { cur[n++] = c; c = c->nextSibling; }
    }
    for (i = 1; i < level && n > 0; i++) {
        int m = 0, j;
        next = (const CommentNode **)calloc((size_t)t->count + 1, sizeof(*next));
        if (!next) { free(cur); return 0; }
        for (j = 0; j < n; j++) {
            const CommentNode *c;
            for (c = cur[j]->firstChild; c; c = c->nextSibling) next[m++] = c;
        }
        free(cur);
        cur = next;
        n = m;
    }
    free(cur);
    return n;
}

static int preorder_ids(const CommentTree *t, int *out, int max)
{
    const CommentNode **stack;
    int top = 0, n = 0;
    if (!t || !t->root) return 0;
    stack = (const CommentNode **)calloc((size_t)t->count + 2, sizeof(*stack));
    if (!stack) return 0;
    {
        const CommentNode *c;
        int k = 0, idx = 0;
        for (c = t->root->firstChild; c; c = c->nextSibling) k++;
        /* 栈后进先出：逆序入栈以保证按兄弟顺序访问 */
        for (c = t->root->firstChild; c; c = c->nextSibling) stack[top + k - 1 - idx++] = c;
        top += k;
    }
    while (top > 0) {
        const CommentNode *node = stack[--top];
        const CommentNode *c;
        int k = 0, idx = 0;
        if (n < max) out[n++] = node->id;
        for (c = node->firstChild; c; c = c->nextSibling) k++;
        for (c = node->firstChild; c; c = c->nextSibling) stack[top + k - 1 - idx++] = c;
        top += k;
    }
    free(stack);
    return n;
}

static int postorder_ids(const CommentTree *t, int *out, int max)
{
    const CommentNode **stack;
    const CommentNode **outstack;
    int top = 0, n = 0;
    if (!t || !t->root) return 0;
    stack = (const CommentNode **)calloc((size_t)t->count + 2, sizeof(*stack));
    outstack = (const CommentNode **)calloc((size_t)t->count + 2, sizeof(*outstack));
    if (!stack || !outstack) { free(stack); free(outstack); return 0; }
    stack[top++] = t->root;
    while (top > 0) {
        const CommentNode *node = stack[--top];
        const CommentNode *c;
        outstack[n++] = node;
        for (c = node->firstChild; c; c = c->nextSibling) stack[top++] = c;
    }
    {
        int k = 0;
        while (n > 0) {
            const CommentNode *node = outstack[--n];
            if (node->id != 0 && k < max) out[k++] = node->id;
        }
        free(stack);
        free(outstack);
        return k;
    }
}

static int levelorder_ids(const CommentTree *t, int *out, int max)
{
    const CommentNode **queue;
    int head = 0, tail = 0, n = 0;
    if (!t || !t->root) return 0;
    queue = (const CommentNode **)calloc((size_t)t->count + 2, sizeof(*queue));
    if (!queue) return 0;
    {
        const CommentNode *c;
        for (c = t->root->firstChild; c; c = c->nextSibling) queue[tail++] = c;
    }
    while (head < tail) {
        const CommentNode *node = queue[head++];
        const CommentNode *c;
        if (n < max) out[n++] = node->id;
        for (c = node->firstChild; c; c = c->nextSibling) queue[tail++] = c;
    }
    free(queue);
    return n;
}

int ct_traverse(const CommentTree *t, int order, int *out, int max)
{
    if (order == 1) return preorder_ids(t, out, max);
    if (order == 2) return postorder_ids(t, out, max);
    return levelorder_ids(t, out, max);
}

int ct_search(const CommentTree *t, const char *keyword, int *out, int max)
{
    int all[MAX_IDS], n, i, k = 0;
    if (!keyword || keyword[0] == '\0') return 0;
    n = preorder_ids(t, all, MAX_IDS);
    for (i = 0; i < n && k < max; i++) {
        const CommentNode *node = ct_find(t, all[i]);
        if (strstr(node->author, keyword) || strstr(node->content, keyword)) out[k++] = node->id;
    }
    return k;
}

void ct_stats(const CommentTree *t, int *total, int *roots, int *leaves,
              int *depth, int *maxWidth)
{
    const CommentNode **cur = NULL, **next;
    int len, n, j, h = 0, w = 0;
    *total = *roots = *leaves = *depth = *maxWidth = 0;
    if (!t || !t->root) return;
    len = children_chain_size(t->root->firstChild);
    cur = (const CommentNode **)calloc((size_t)(len > 0 ? len : 1), sizeof(*cur));
    if (!cur) return;
    n = 0;
    {
        const CommentNode *c;
        for (c = t->root->firstChild; c; c = c->nextSibling) cur[n++] = c;
    }
    while (n > 0) {
        int m = 0;
        h++;
        if (n > w) w = n;
        next = (const CommentNode **)calloc((size_t)t->count + 1, sizeof(*next));
        if (!next) { free(cur); return; }
        for (j = 0; j < n; j++) {
            const CommentNode *node = cur[j];
            const CommentNode *c;
            (*total)++;
            if (node->parentId == 0) (*roots)++;
            if (!node->firstChild) (*leaves)++;
            for (c = node->firstChild; c; c = c->nextSibling) next[m++] = c;
        }
        free(cur);
        cur = next;
        n = m;
    }
    free(cur);
    *depth = h;
    *maxWidth = w;
}

/* ==================== 展示与排序 ==================== */

static void print_node_line(const CommentNode *node, const char *prefix, const char *branch)
{
    char text[256];
    size_t i, k = 0;
    for (i = 0; node->content[i] && k < sizeof(text) - 1; i++) {
        char c = node->content[i];
        text[k++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
    }
    text[k] = '\0';
    printf("%s%s[#%d] %s  %s  likes=%d | %s\n",
           prefix ? prefix : "", branch ? branch : "",
           node->id, node->author, node->createdAt, node->likes, text);
}

static void print_recursive(const CommentNode *parent, const char *prefix)
{
    int n = children_chain_size(parent->firstChild);
    const CommentNode *c;
    int i = 0;
    char childPrefix[512];
    for (c = parent->firstChild; c; c = c->nextSibling, i++) {
        int last = (i == n - 1);
        snprintf(childPrefix, sizeof(childPrefix), "%s%s",
                 prefix ? prefix : "", last ? "    " : "│   ");
        print_node_line(c, prefix ? prefix : "", last ? "└── " : "├── ");
        print_recursive(c, childPrefix);
    }
}

void ct_print_tree(const CommentTree *t)
{
    if (!t || !t->root || !t->root->firstChild) {
        printf("（暂无评论）\n");
        return;
    }
    print_recursive(t->root, "");
}

void ct_print_subtree(const CommentTree *t, int id)
{
    const CommentNode *node = ct_find(t, id);
    if (!node) {
        printf("评论 #%d 不存在\n", id);
        return;
    }
    print_node_line(node, "", "");
    print_recursive(node, "");
}

static void append_ch(char *buf, size_t cap, size_t *len, char ch)
{
    if (*len + 1 < cap) {
        buf[(*len)++] = ch;
        buf[*len] = '\0';
    }
}

static void append_bracket(const CommentNode *parent, char *buf, size_t cap)
{
    size_t len = strlen(buf);
    const CommentNode *c;
    for (c = parent->firstChild; c; c = c->nextSibling) {
        char label[128];
        snprintf(label, sizeof(label), "#%d%s", c->id, c->author);
        snprintf(buf + len, cap - len, "%s", label);
        len = strlen(buf);
        if (c->firstChild) {
            append_ch(buf, cap, &len, '(');
            append_bracket(c, buf, cap);
            len = strlen(buf);
            append_ch(buf, cap, &len, ')');
        }
        if (c->nextSibling) append_ch(buf, cap, &len, ',');
    }
}

void ct_bracket_notation(const CommentTree *t, char *buf, size_t cap)
{
    buf[0] = '\0';
    if (t && t->root) append_bracket(t->root, buf, cap);
}

static int g_sort_key = 1;
static int g_sort_asc = 0;

static int cmp_node(const void *a, const void *b)
{
    const CommentNode *x = *(const CommentNode *const *)a;
    const CommentNode *y = *(const CommentNode *const *)b;
    int cmp;
    if (g_sort_key == 2) {
        cmp = (x->likes > y->likes) - (x->likes < y->likes);
    } else {
        cmp = strcmp(x->createdAt, y->createdAt);
        if (cmp == 0) cmp = (x->id > y->id) - (x->id < y->id);
    }
    return g_sort_asc ? cmp : -cmp;
}

void ct_sort_children(CommentTree *t, int key, int ascending)
{
    const CommentNode **queue;
    int head = 0, tail = 0;
    if (!t || !t->root) return;
    g_sort_key = key;
    g_sort_asc = ascending;
    queue = (const CommentNode **)calloc((size_t)t->count + 2, sizeof(*queue));
    if (!queue) return;
    queue[tail++] = t->root;
    while (head < tail) {
        CommentNode *parent = (CommentNode *)queue[head++];
        int n = children_chain_size(parent->firstChild);
        CommentNode **kids;
        CommentNode *tailNode = NULL;
        int i;
        if (n <= 1) {
            const CommentNode *c;
            for (c = parent->firstChild; c; c = c->nextSibling) queue[tail++] = c;
            continue;
        }
        kids = (CommentNode **)calloc((size_t)n, sizeof(*kids));
        if (!kids) continue;
        i = 0;
        {
            CommentNode *c;
            for (c = parent->firstChild; c; c = c->nextSibling) kids[i++] = c;
        }
        qsort(kids, (size_t)n, sizeof(*kids), cmp_node);
        parent->firstChild = NULL;
        for (i = 0; i < n; i++) {
            kids[i]->nextSibling = NULL;
            if (!parent->firstChild) parent->firstChild = kids[i];
            else tailNode->nextSibling = kids[i];
            tailNode = kids[i];
            queue[tail++] = kids[i];
        }
        refresh_order(parent);
        free(kids);
    }
    free(queue);
}

/* ==================== 文本持久化（转义 | 与换行） ==================== */

static void encode_field(const char *src, char *dst, size_t cap)
{
    size_t i, k = 0;
    for (i = 0; src[i] && k + 3 < cap; i++) {
        switch (src[i]) {
            case '\\': dst[k++] = '\\'; dst[k++] = '\\'; break;
            case '|':  dst[k++] = '\\'; dst[k++] = '|';  break;
            case '\n': dst[k++] = '\\'; dst[k++] = 'n';  break;
            case '\r': dst[k++] = '\\'; dst[k++] = 'r';  break;
            case '\t': dst[k++] = '\\'; dst[k++] = 't';  break;
            default:   dst[k++] = src[i]; break;
        }
    }
    dst[k] = '\0';
}

static void decode_field(const char *src, char *dst, size_t cap)
{
    size_t i, k = 0;
    for (i = 0; src[i] && k + 1 < cap; i++) {
        if (src[i] == '\\' && src[i + 1]) {
            char e = src[++i];
            if (e == 'n') dst[k++] = '\n';
            else if (e == 'r') dst[k++] = '\r';
            else if (e == 't') dst[k++] = '\t';
            else dst[k++] = e;
        } else {
            dst[k++] = src[i];
        }
    }
    dst[k] = '\0';
}

static int split_fields(char *line, char *fields[7])
{
    int n = 0;
    char *p = line, *start = line;
    while (*p && n < 7) {
        if (*p == '\\' && p[1]) { p += 2; continue; }
        if (*p == '|' && n < 6) {
            *p = '\0';
            fields[n++] = start;
            start = p + 1;
        }
        p++;
    }
    if (n == 6 && *start != '\0') fields[n++] = start;
    return (n == 7) ? 7 : 0;
}

static int parse_int_strict(const char *s, int *out)
{
    char *end;
    long v;
    if (!s || !*s) return 0;
    v = strtol(s, &end, 10);
    if (*end != '\0' || v < 0 || v > 1000000000) return 0;
    *out = (int)v;
    return 1;
}

int ct_save(const CommentTree *t, const char *path)
{
    FILE *fp;
    int id;
    if (!t || !t->index) return 0;
    fp = fopen(path, "w");
    if (!fp) return 0;
    fprintf(fp, "# 树形评论系统数据文件（纯 C 版）\n");
    fprintf(fp, "# 字段: id|parentId|order|author|content|createdAt|likes\n");
    for (id = 1; id < t->nextId; id++) {
        CommentNode *n = ct_find(t, id);
        char a[MAX_AUTHOR * 3 + 4], c[MAX_CONTENT * 3 + 4];
        if (!n) continue;
        refresh_order(ct_find(t, n->parentId));
        encode_field(n->author, a, sizeof(a));
        encode_field(n->content, c, sizeof(c));
        fprintf(fp, "%d|%d|%d|%s|%s|%s|%d\n",
                n->id, n->parentId, n->order, a, c, n->createdAt, n->likes);
    }
    return fclose(fp) == 0;
}

int ct_load(CommentTree *t, const char *path)
{
    FILE *fp = fopen(path, "r");
    CommentNode *recs = NULL;
    CommentNode **nodes = NULL;
    CommentTree tmp;
    char line[MAX_LINE];
    int cap = 0, n = 0, i, ok = 1;

    if (!fp) return 0;
    ct_init(&tmp);
    while (fgets(line, sizeof(line), fp)) {
        char *fields[7];
        CommentNode rec;
        int id, parentId, order, likes;
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') line[len - 1] = '\0';
        if (len > 1 && line[len - 2] == '\r') line[len - 2] = '\0';
        if (line[0] == '\0' || line[0] == '#') continue;
        if (split_fields(line, fields) != 7) { ok = 0; break; }
        if (!parse_int_strict(fields[0], &id) ||
            !parse_int_strict(fields[1], &parentId) ||
            !parse_int_strict(fields[2], &order) ||
            !parse_int_strict(fields[6], &likes) || id <= 0) {
            ok = 0; break;
        }
        if (n == cap) {
            int newCap = cap ? cap * 2 : 16;
            CommentNode *p = (CommentNode *)realloc(recs, (size_t)newCap * sizeof(CommentNode));
            if (!p) { ok = 0; break; }
            recs = p;
            cap = newCap;
        }
        memset(&rec, 0, sizeof(rec));
        rec.id = id;
        rec.parentId = parentId;
        rec.order = order;
        rec.likes = likes;
        decode_field(fields[3], rec.author, sizeof(rec.author));
        decode_field(fields[4], rec.content, sizeof(rec.content));
        decode_field(fields[5], rec.createdAt, sizeof(rec.createdAt));
        if (!valid_text(rec.author, MAX_AUTHOR) || !valid_text(rec.content, MAX_CONTENT)) {
            ok = 0; break;
        }
        recs[n++] = rec;
    }
    fclose(fp);
    if (!ok || n == 0) { free(recs); ct_destroy(&tmp); return ok && n == 0; }

    /* 为每个记录分配独立堆结点并建索引 */
    nodes = (CommentNode **)calloc((size_t)n, sizeof(*nodes));
    if (!nodes) { free(recs); ct_destroy(&tmp); return 0; }
    for (i = 0; i < n; i++) {
        CommentNode *node;
        if (recs[i].id >= tmp.capacity && !ensure_index(&tmp, recs[i].id)) { ok = 0; break; }
        if (tmp.index[recs[i].id]) { ok = 0; break; }  /* 重复编号 */
        node = (CommentNode *)malloc(sizeof(CommentNode));
        if (!node) { ok = 0; break; }
        *node = recs[i];
        node->firstChild = NULL;
        node->nextSibling = NULL;
        nodes[i] = node;
        tmp.index[node->id] = node;
        tmp.count++;
    }
    /* 检查父结点存在且无环 */
    for (i = 0; ok && i < n; i++) {
        int cur = recs[i].parentId, steps = 0;
        if (cur != 0 && !ct_find(&tmp, cur)) { ok = 0; break; }
        while (cur != 0) {
            const CommentNode *p;
            if (++steps > n || cur == recs[i].id) { ok = 0; break; }
            p = ct_find(&tmp, cur);
            if (!p) { ok = 0; break; }
            cur = p->parentId;
        }
    }
    /* 按 (order, id) 升序将每个结点插入父结点的孩子链表 */
    for (i = 0; ok && i < n; i++) {
        CommentNode *node = nodes[i];
        CommentNode *parent = (node->parentId == 0) ? tmp.root : tmp.index[node->parentId];
        CommentNode **link = &parent->firstChild;
        while (*link && ((*link)->order < node->order ||
               ((*link)->order == node->order && (*link)->id < node->id))) {
            link = &(*link)->nextSibling;
        }
        node->nextSibling = *link;
        *link = node;
    }
    if (ok) {
        tmp.nextId = 1;
        for (i = 0; i < n; i++) if (recs[i].id >= tmp.nextId) tmp.nextId = recs[i].id + 1;
        ct_destroy(t);
        *t = tmp;
    } else {
        for (i = 0; i < n; i++) {
            if (nodes[i] && tmp.index[nodes[i]->id] == nodes[i]) {
                tmp.index[nodes[i]->id] = NULL;
                free(nodes[i]);
            }
        }
        ct_destroy(&tmp);
    }
    free(nodes);
    free(recs);
    return ok;
}

void ct_load_demo(CommentTree *t)
{
    int c1, c2, c3, r1, r2;
    ct_destroy(t);
    ct_init(t);
    c1 = ct_post(t, "小明", "树结构原来可以用来组织评论的层级关系，太直观了！");
    c2 = ct_post(t, "小红", "请问删除一条评论时，它的子回复应该怎么处理？");
    c3 = ct_post(t, "老师", "本次作业要求用树结构存储评论，并提交 Git 仓库地址。");
    r1 = ct_reply(t, c1, "小刚", "每个结点用 firstChild 指向第一条回复，用 nextSibling 指向下一条同级回复。");
    ct_reply(t, r1, "小明", "这就是孩子兄弟表示法，任意多叉树都能转成二叉树来处理。");
    ct_reply(t, c1, "小丽", "层序遍历还能按层级输出评论，做展示很方便。");
    r2 = ct_reply(t, c2, "同学A", "常见做法：级联删除整棵子树，或者只删当前结点并保留子回复。");
    ct_reply(t, r2, "小红", "明白了，我在菜单里把两种删除方式都做出来。");
    ct_reply(t, c2, "老师", "建议两种策略都支持，并在 README 中说明复杂度与区别。");
    ct_reply(t, c3, "小丽", "收到，我会把运行截图和单元测试一起放进仓库。");
    ct_like(t, r2, 5);
    ct_like(t, c1, 3);
}

/* ==================== 交互式菜单 ==================== */

static int read_line(const char *prompt, char *buf, size_t cap)
{
    int c;
    size_t i = 0;
    if (prompt) { printf("%s", prompt); fflush(stdout); }
    while ((c = getchar()) != EOF && c != '\n') {
        if (i + 1 < cap) buf[i++] = (char)c;
    }
    if (c == EOF && i == 0) return 0;
    while (i > 0 && (buf[i - 1] == '\r' || buf[i - 1] == '\n')) i--;
    buf[i] = '\0';
    return 1;
}

static int read_int(const char *prompt, int *out)
{
    char buf[64], *end;
    long v;
    if (!read_line(prompt, buf, sizeof(buf))) return 0;
    v = strtol(buf, &end, 10);
    if (end == buf || *end != '\0') { *out = -1; return 1; }
    *out = (int)v;
    return 1;
}

static void print_ids(const char *title, const int *ids, int n)
{
    int i;
    printf("%s（%d 条）: ", title, n);
    for (i = 0; i < n; i++) printf("%s#%d", i ? " -> " : "", ids[i]);
    printf("\n");
}

static void print_menu(void)
{
    printf("\n========== 树形评论系统（纯 C 版） ==========\n"
           " 1  发表顶层评论\n"
           " 2  回复评论\n"
           " 3  删除评论（级联 / 保留子回复）\n"
           " 4  修改评论内容\n"
           " 5  点赞 / 取消点赞\n"
           " 6  树形展示全部评论\n"
           " 7  遍历展示（先序 / 后序 / 层序）\n"
           " 8  查看某条评论及其子回复\n"
           " 9  查看根到某条评论的路径\n"
           "10  统计信息\n"
           "11  同级回复排序（时间 / 点赞）\n"
           "12  保存数据\n"
           "13  加载数据\n"
           "14  载入示例数据\n"
           "15  关键词搜索\n"
           "16  查看结点的树关系\n"
           "17  括号表示法输出\n"
           " 0  退出\n"
           "请选择: ");
    fflush(stdout);
}

static void show_demo(const CommentTree *t)
{
    int ids[MAX_IDS], n, total, roots, leaves, depth, width;
    char bracket[8192];
    printf("========== 评论树（孩子兄弟表示法） ==========\n");
    ct_print_tree(t);
    printf("\n========== 遍历与统计 ==========\n");
    n = ct_traverse(t, 1, ids, MAX_IDS); print_ids("先序", ids, n);
    n = ct_traverse(t, 2, ids, MAX_IDS); print_ids("后序", ids, n);
    n = ct_traverse(t, 3, ids, MAX_IDS); print_ids("层序", ids, n);
    ct_stats(t, &total, &roots, &leaves, &depth, &width);
    printf("评论总数: %d | 顶层评论: %d | 叶子评论: %d | 树深度: %d | 最大层宽: %d\n",
           total, roots, leaves, depth, width);
    ct_bracket_notation(t, bracket, sizeof(bracket));
    printf("括号表示法: %s\n", bracket);
}

int comment_system_main(int argc, char **argv)
{
    CommentTree tree;
    char dataFile[256] = DEFAULT_DATA;
    char author[MAX_AUTHOR + 1], content[MAX_CONTENT + 1], path[256];
    int demo = 0, choice, id, mode, n;
    int ids[MAX_IDS];
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--demo") == 0) demo = 1;
        else if (strcmp(argv[i], "--file") == 0 && i + 1 < argc) {
            snprintf(dataFile, sizeof(dataFile), "%s", argv[++i]);
        } else {
            printf("用法: %s [--demo] [--file <data.txt>]\n", argv[0]);
            return 0;
        }
    }

    ct_init(&tree);
    if (demo) {
        ct_load_demo(&tree);
        show_demo(&tree);
        ct_destroy(&tree);
        return 0;
    }
    if (!ct_load(&tree, dataFile)) ct_load_demo(&tree);

    printf("========== 简易树形评论系统 ==========\n"
           "采用孩子兄弟表示法存储多级评论，输入 0 退出。\n");
    while (1) {
        print_menu();
        if (!read_int("", &choice)) break;
        if (choice == 0) { printf("感谢使用，再见！\n"); break; }
        switch (choice) {
            case 1:
                if (!read_line("昵称: ", author, sizeof(author)) ||
                    !read_line("评论内容: ", content, sizeof(content))) { choice = 0; break; }
                id = ct_post(&tree, author, content);
                printf("%s\n", id > 0 ? "发表成功" : "发表失败：昵称或内容为空/超长");
                break;
            case 2:
                if (!read_int("回复哪条评论（编号）: ", &id)) { choice = 0; break; }
                if (!read_line("昵称: ", author, sizeof(author)) ||
                    !read_line("回复内容: ", content, sizeof(content))) { choice = 0; break; }
                mode = ct_reply(&tree, id, author, content);
                printf("%s\n", mode > 0 ? "回复成功" : "回复失败：父评论不存在或输入不合法");
                break;
            case 3:
                if (!read_int("要删除的评论编号: ", &id)) { choice = 0; break; }
                printf("1 = 级联删除整棵子树；2 = 仅删本条并保留子回复: ");
                if (!read_int("", &mode)) { choice = 0; break; }
                printf("%s\n", ct_remove(&tree, id, mode != 2) ? "删除成功" : "删除失败：评论不存在");
                break;
            case 4:
                if (!read_int("要修改的评论编号: ", &id)) { choice = 0; break; }
                if (!read_line("新内容: ", content, sizeof(content))) { choice = 0; break; }
                printf("%s\n", ct_edit(&tree, id, content) ? "修改成功" : "修改失败");
                break;
            case 5:
                if (!read_int("评论编号: ", &id)) { choice = 0; break; }
                printf("1 = 点赞，2 = 取消点赞: ");
                if (!read_int("", &mode)) { choice = 0; break; }
                printf("%s\n", ct_like(&tree, id, mode == 2 ? -1 : 1) ? "操作成功" : "操作失败");
                break;
            case 6:
                ct_print_tree(&tree);
                break;
            case 7:
                printf("1 = 先序遍历，2 = 后序遍历，3 = 层序遍历: ");
                if (!read_int("", &mode)) { choice = 0; break; }
                n = ct_traverse(&tree, mode, ids, MAX_IDS);
                print_ids(mode == 1 ? "先序" : (mode == 2 ? "后序" : "层序"), ids, n);
                break;
            case 8:
                if (!read_int("评论编号: ", &id)) { choice = 0; break; }
                ct_print_subtree(&tree, id);
                break;
            case 9:
                if (!read_int("评论编号: ", &id)) { choice = 0; break; }
                n = ct_path_to_root(&tree, id, ids, MAX_IDS);
                if (n == 0) printf("路径不存在\n");
                else print_ids("路径（0 -> 目标）", ids, n);
                break;
            case 10: {
                int total, roots, leaves, depth, width;
                ct_stats(&tree, &total, &roots, &leaves, &depth, &width);
                printf("评论总数: %d | 顶层评论: %d | 叶子评论: %d | 树深度: %d | 最大层宽: %d\n",
                       total, roots, leaves, depth, width);
                break;
            }
            case 11:
                printf("排序依据：1 = 时间，2 = 点赞；升序？1 = 是，0 = 否: ");
                if (!read_int("", &mode) || !read_int("", &id)) { choice = 0; break; }
                ct_sort_children(&tree, mode == 1 ? 1 : 2, id == 1);
                printf("排序完成\n");
                break;
            case 12:
                if (!read_line("保存路径（回车使用 " DEFAULT_DATA "）: ", path, sizeof(path))) { choice = 0; break; }
                if (path[0] == '\0') snprintf(path, sizeof(path), "%s", dataFile);
                printf("%s\n", ct_save(&tree, path) ? "保存成功" : "保存失败");
                break;
            case 13:
                if (!read_line("加载路径（回车使用 " DEFAULT_DATA "）: ", path, sizeof(path))) { choice = 0; break; }
                if (path[0] == '\0') snprintf(path, sizeof(path), "%s", dataFile);
                if (ct_load(&tree, path)) {
                    snprintf(dataFile, sizeof(dataFile), "%s", path);
                    printf("加载成功\n");
                } else {
                    printf("加载失败：文件不存在或格式错误\n");
                }
                break;
            case 14:
                ct_load_demo(&tree);
                printf("已载入示例数据\n");
                ct_print_tree(&tree);
                break;
            case 15:
                if (!read_line("输入作者或内容关键词: ", content, sizeof(content))) { choice = 0; break; }
                n = ct_search(&tree, content, ids, MAX_IDS);
                print_ids("搜索结果", ids, n);
                break;
            case 16:
                if (!read_int("评论编号: ", &id)) { choice = 0; break; }
                if (!ct_find(&tree, id)) { printf("评论不存在\n"); break; }
                n = ct_children_of(&tree, id, ids, MAX_IDS);    print_ids("孩子", ids, n);
                n = ct_siblings_of(&tree, id, ids, MAX_IDS);   print_ids("兄弟", ids, n);
                n = ct_ancestors_of(&tree, id, ids, MAX_IDS);  print_ids("祖先", ids, n);
                n = ct_descendants_of(&tree, id, ids, MAX_IDS); print_ids("子孙", ids, n);
                printf("双亲: %d | 所在层次: %d | 该层宽度: %d\n",
                       ct_find(&tree, id)->parentId, ct_depth_of(&tree, id),
                       ct_width_at_level(&tree, ct_depth_of(&tree, id)));
                break;
            case 17: {
                char bracket[8192];
                ct_bracket_notation(&tree, bracket, sizeof(bracket));
                printf("括号表示法: %s\n", bracket);
                break;
            }
            default:
                printf("无效选项\n");
        }
    }
    ct_destroy(&tree);
    return 0;
}

#ifndef COMMENT_SYSTEM_NO_MAIN
int main(int argc, char **argv)
{
    return comment_system_main(argc, argv);
}
#endif
