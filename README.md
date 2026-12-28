# 作业2：树结构应用 —— 简易评论系统

按课程要求用 **纯 C99** 实现的多级评论系统，以**树的孩子兄弟表示法（左孩子-右兄弟）**存储任意层级的评论与回复，并辅以动态数组索引实现按编号 O(1) 定位。仅使用 C 标准库，零第三方依赖，与作业1《C版本-音乐播放器实现步骤》保持同一工程规范。

## 目录结构

```text
.
├── comment-system/
│   └── comment_system.c      # 实验要求的源文件（完整实现）
├── tests/
│   └── test_comment_system.c # 数据结构单元测试（83 项断言）
├── data/
│   └── comments.txt          # 示例 / 持久化数据
├── docs/
│   ├── run_demo.txt          # --demo 模式运行实录
│   ├── run_interactive.txt   # 交互式菜单功能演示实录
│   └── demo.html             # 可选可视化演示页（纯前端，不参与编译）
├── .vscode/                  # VSCode 编译与调试配置
├── Makefile                  # 一键编译 / 运行 / 测试
└── README.md
```

## 数据结构与功能

```text
虚拟根结点 (id = 0)
   ├── 顶层评论 #1 ──firstChild──> 回复 #4 ──firstChild──> 回复 #5
   │      └──nextSibling──> 回复 #6
   └── 顶层评论 #2
          └─ ...
```

| 成员 | 含义 |
| --- | --- |
| `CommentNode.firstChild` | 指向该评论的**第一条子回复**（孩子指针） |
| `CommentNode.nextSibling` | 指向**下一条同级回复**（兄弟指针） |
| `CommentNode` 其余字段 | `id`、`parentId`、`order`（同级序号）、`author`、`content`、`createdAt`、`likes` |
| `CommentTree.index` | 动态数组索引，`index[id] -> CommentNode*`，已删除位置置 `NULL` |

任意多叉树通过孩子兄弟链表等价转换为二叉树，可直接套用二叉树的遍历算法。

主菜单功能：

1. 发表顶层评论、回复任意已有评论（维护同级顺序）
2. 删除评论：**级联删除整棵子树**，或**仅删当前结点并把子回复上移到父结点**
3. 修改评论内容、点赞 / 取消点赞（点赞数不小于 0）
4. 树形缩进展示、子树展示、根到目标评论的路径
5. **先序 / 后序 / 层序**三种遍历输出
6. 关键词搜索、树关系查询（双亲 / 孩子 / 兄弟 / 祖先 / 子孙 / 所在层次 / 层宽）
7. 统计评论总数、顶层评论数、叶子数、树深度、最大层宽
8. 同级回复按时间或点赞数排序；括号表示法（广义表）输出整棵树
9. 文本文件保存与加载（`|` 与换行等特殊字符自动转义，加载时检查编号唯一、父结点存在与无环）
10. 内置示例数据

## 编译与运行

### Windows（VSCode + MinGW-w64）

1. 用 VSCode 打开本仓库根目录，安装 Microsoft C/C++ 扩展。
2. 打开 `comment-system/comment_system.c`，按 `Ctrl+Shift+B` 编译，按 `F5` 运行调试。
3. 命令行也可按文档方式编译（UTF-8 源文件转 GBK 输出，适配中文控制台）：

```bash
cd comment-system
gcc comment_system.c -o comment_system.exe -fexec-charset=GBK
./comment_system.exe
```

### Linux / macOS

```bash
make          # 编译到 comment-system/comment_system
make run      # 编译并运行
make demo     # 载入示例数据，展示评论树、遍历、统计与括号表示法
make test     # 运行 83 项单元测试断言
make clean    # 清理编译产物
```

也可通过 `--file <data.txt>` 指定数据文件；首次运行若找不到 `data/comments.txt`，会自动载入内置示例数据。

## 主要操作复杂度

设评论总数为 `n`、树深度为 `h`、某结点直接子回复数为 `k`：

| 操作 | 时间复杂度 | 说明 |
| --- | --- | --- |
| 按编号查找 / 修改 / 点赞 | O(1) | 动态数组直接索引 |
| 回复指定评论 | O(k) | 定位父结点 O(1)，追加到兄弟链尾 O(k) |
| 级联删除 | O(s) | `s` 为被删子树结点数 |
| 仅删当前结点并上移子回复 | O(k) | 直接拼接孩子链表，不复制子树 |
| 先序 / 后序 / 层序遍历 | O(n) | 迭代实现，避免深树递归栈溢出 |
| 统计信息 | O(n) | 按层遍历，同时得到深度与最大层宽 |
| 同级排序 | O(n log k) | 逐层 `qsort` |
| 根到某结点路径 / 祖先查询 | O(h) | 沿 `parentId` 回溯 |

## 相对基础版的稳健性改进

- 统一 `read_line` 读取输入，超长输入截断而不污染后续菜单；非法编号与 EOF（Ctrl+Z / Ctrl+D）均安全退出，不死循环。
- 所有 `malloc` / `calloc` / `realloc` 均判空；`ct_destroy` 递归释放全部结点与索引，删除结点后及时 `free`，无内存泄漏（已用 AddressSanitizer + UBSan 验证）。
- 保存格式对 `|`、`\`、换行、制表符做转义，加载时逆转义；支持文件中记录乱序，按 `order` 字段还原同级顺序，并拒绝重复编号、父结点缺失与成环数据。
- 括号内树输出、路径查询等均做缓冲区边界控制，避免越界写。

## 提交说明

本仓库即作业代码，推送到自己的 GitHub / Gitee / GitCode / GitLab 仓库后，把仓库地址提交到作业系统即可：

```bash
git init
git add .
git commit -m "完成作业2：树结构简易评论系统"
git branch -M main
git remote add origin <你的仓库地址>
git push -u origin main
```
