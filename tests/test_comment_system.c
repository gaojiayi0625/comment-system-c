/*
 * 数据结构单元测试：直接编译 comment_system.c，屏蔽其 main 后测试各函数。
 * Linux/macOS: make test
 * Windows(MinGW): gcc -std=c99 -Wall -Wextra tests/test_comment_system.c -o tests/test_comment_system.exe -fexec-charset=GBK
 */

#define COMMENT_SYSTEM_NO_MAIN
#include "../comment-system/comment_system.c"

#include <assert.h>

static int passed = 0;

#define CHECK(cond) do {                                        \
    assert(cond);                                               \
    passed++;                                                   \
} while (0)

static void ids_equal(const CommentTree *t, int order, const int *expect, int n)
{
    int ids[MAX_IDS], got, i;
    got = ct_traverse(t, order, ids, MAX_IDS);
    CHECK(got == n);
    for (i = 0; i < n && i < got; i++) CHECK(ids[i] == expect[i]);
}

static void testInsertAndTraversal(void)
{
    CommentTree t;
    int a, b, a1, a2, a11, total, roots, leaves, depth, width;
    int ids[MAX_IDS], n;
    char bracket[1024];

    ct_init(&t);
    a = ct_post(&t, "A", "第一条");
    b = ct_post(&t, "B", "第二条");
    a1 = ct_reply(&t, a, "A1", "回复A");
    a2 = ct_reply(&t, a, "A2", "回复A");
    a11 = ct_reply(&t, a1, "A11", "回复A1");
    CHECK(a == 1 && b == 2 && a1 == 3 && a2 == 4 && a11 == 5);
    CHECK(ct_reply(&t, 999, "X", "不存在") == -1);
    CHECK(ct_post(&t, "", "空昵称") == -1);

    ct_stats(&t, &total, &roots, &leaves, &depth, &width);
    CHECK(total == 5 && roots == 2 && leaves == 3 && depth == 3 && width == 2);

    { const int e[] = {1, 3, 5, 4, 2}; ids_equal(&t, 1, e, 5); }
    { const int e[] = {5, 3, 4, 1, 2}; ids_equal(&t, 2, e, 5); }
    { const int e[] = {1, 2, 3, 4, 5}; ids_equal(&t, 3, e, 5); }

    n = ct_path_to_root(&t, a11, ids, MAX_IDS);
    CHECK(n == 4 && ids[0] == 0 && ids[1] == 1 && ids[2] == 3 && ids[3] == 5);
    CHECK(ct_path_to_root(&t, 999, ids, MAX_IDS) == 0);

    ct_bracket_notation(&t, bracket, sizeof(bracket));
    CHECK(strcmp(bracket, "#1A(#3A1(#5A11),#4A2),#2B") == 0);

    CHECK(ct_edit(&t, a1, "已修改"));
    CHECK(strcmp(ct_find(&t, a1)->content, "已修改") == 0);
    CHECK(!ct_edit(&t, 999, "x"));
    CHECK(ct_like(&t, a, 3));
    CHECK(ct_like(&t, a, -10));
    CHECK(ct_find(&t, a)->likes == 0);

    n = ct_search(&t, "A1", ids, MAX_IDS);
    CHECK(n == 2 && ids[0] == 3 && ids[1] == 5);
    ct_destroy(&t);
    CHECK(t.root == NULL);
}

static void testRemoveCascade(void)
{
    CommentTree t;
    int a, b, a1, a11, total, roots, leaves, depth, width;
    ct_init(&t);
    a = ct_post(&t, "A", "root");
    b = ct_post(&t, "B", "root2");
    a1 = ct_reply(&t, a, "A1", "child");
    a11 = ct_reply(&t, a1, "A11", "grandchild");
    CHECK(ct_remove(&t, a, 1));
    CHECK(ct_find(&t, a) == NULL && ct_find(&t, a1) == NULL && ct_find(&t, a11) == NULL);
    CHECK(ct_find(&t, b) != NULL);
    ct_stats(&t, &total, &roots, &leaves, &depth, &width);
    CHECK(total == 1 && roots == 1 && leaves == 1 && depth == 1);
    CHECK(!ct_remove(&t, 999, 1) && !ct_remove(&t, 0, 1));
    ct_destroy(&t);
}

static void testRemoveKeepChildren(void)
{
    CommentTree t;
    int a, a1, a2, a11;
    ct_init(&t);
    a = ct_post(&t, "A", "root");
    ct_post(&t, "B", "root2");
    a1 = ct_reply(&t, a, "A1", "first");
    a2 = ct_reply(&t, a, "A2", "second");
    a11 = ct_reply(&t, a1, "A11", "nested");
    CHECK(ct_remove(&t, a, 0));
    CHECK(ct_find(&t, a) == NULL);
    CHECK(ct_find(&t, a1) && ct_find(&t, a2) && ct_find(&t, a11));
    CHECK(ct_find(&t, a1)->parentId == 0);
    CHECK(ct_find(&t, a2)->parentId == 0);
    CHECK(ct_find(&t, a11)->parentId == a1);
    { const int e[] = {3, 4, 2, 5}; ids_equal(&t, 3, e, 4); }
    ct_destroy(&t);
}

static void testSortAndRelations(void)
{
    CommentTree t;
    int a, r1, r2, r3, ids[MAX_IDS], n;
    ct_init(&t);
    a = ct_post(&t, "A", "root");
    r1 = ct_reply(&t, a, "U1", "low");
    r2 = ct_reply(&t, a, "U2", "high");
    r3 = ct_reply(&t, a, "U3", "mid");
    ct_like(&t, r1, 1);
    ct_like(&t, r2, 5);
    ct_like(&t, r3, 3);
    ct_sort_children(&t, 2, 0);  /* 按点赞降序 */
    { const int e[] = {1, 3, 4, 2}; ids_equal(&t, 3, e, 4); }
    ct_sort_children(&t, 2, 1);  /* 按点赞升序 */
    { const int e[] = {1, 2, 4, 3}; ids_equal(&t, 3, e, 4); }

    n = ct_children_of(&t, a, ids, MAX_IDS);
    CHECK(n == 3 && ids[0] == 2 && ids[1] == 4 && ids[2] == 3);
    n = ct_siblings_of(&t, r1, ids, MAX_IDS);
    CHECK(n == 2 && ids[0] == 4 && ids[1] == 3);
    n = ct_descendants_of(&t, a, ids, MAX_IDS);
    CHECK(n == 3 && ids[0] == 2 && ids[1] == 4 && ids[2] == 3);
    CHECK(ct_descendants_of(&t, r1, ids, MAX_IDS) == 0);
    CHECK(ct_depth_of(&t, 0) == 0 && ct_depth_of(&t, a) == 1 && ct_depth_of(&t, 999) == -1);
    CHECK(ct_width_at_level(&t, 1) == 1 && ct_width_at_level(&t, 2) == 3 &&
          ct_width_at_level(&t, 3) == 0);
    ct_destroy(&t);
}

static void testPersistence(void)
{
    const char *path = "/tmp/test_comment_system.txt";
    CommentTree t;
    int a, a1, total, roots, leaves, depth, width;
    FILE *fp;

    ct_init(&t);
    a = ct_post(&t, "小明", "含|竖线、\\反斜杠\n与换行");
    a1 = ct_reply(&t, a, "小红", "回复\\内容");
    ct_post(&t, "小刚", "第二条");
    CHECK(ct_reply(&t, a, "小丽", "第三条回复") == 4);
    CHECK(ct_remove(&t, a, 0));  /* 同级顺序变为 #2 -> #4 -> #3（与 id 顺序不同） */
    ct_like(&t, a1, 7);
    CHECK(ct_save(&t, path));
    ct_destroy(&t);

    ct_init(&t);
    CHECK(ct_load(&t, path));
    { const int e[] = {2, 4, 3}; ids_equal(&t, 3, e, 3); }
    ct_stats(&t, &total, &roots, &leaves, &depth, &width);
    CHECK(total == 3 && roots == 3 && leaves == 3 && depth == 1 && width == 3);
    CHECK(ct_find(&t, 2) && strcmp(ct_find(&t, 2)->content, "回复\\内容") == 0);
    CHECK(ct_find(&t, 2)->likes == 7);
    CHECK(ct_reply(&t, 4, "新用户", "加载后继续回复") == 5);
    ct_destroy(&t);

    /* 文件记录乱序且 parentId 在子之后，也能按 order 正确重建 */
    fp = fopen(path, "w");
    CHECK(fp != NULL);
    fprintf(fp, "20|10|0|B|子|2026-01-01 00:00:00|2\n");
    fprintf(fp, "10|0|0|A|父|2026-01-01 00:00:00|1\n");
    fclose(fp);
    ct_init(&t);
    CHECK(ct_load(&t, path));
    CHECK(ct_find(&t, 20) && ct_find(&t, 20)->parentId == 10);
    CHECK(ct_find(&t, 10)->firstChild == ct_find(&t, 20));
    ct_destroy(&t);

    /* 成环数据应拒绝加载 */
    fp = fopen(path, "w");
    CHECK(fp != NULL);
    fprintf(fp, "1|2|0|A|x|2026-01-01 00:00:00|0\n");
    fprintf(fp, "2|1|0|B|y|2026-01-01 00:00:00|0\n");
    fclose(fp);
    ct_init(&t);
    CHECK(!ct_load(&t, path));
    ct_destroy(&t);
    remove(path);
}

int main(void)
{
    testInsertAndTraversal();
    testRemoveCascade();
    testRemoveKeepChildren();
    testSortAndRelations();
    testPersistence();
    printf("\n全部单元测试通过（%d 项断言）！\n", passed);
    return 0;
}
