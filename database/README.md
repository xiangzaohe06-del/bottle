# 数据库设计与交付说明

本目录提供可独立执行的 SQL、完整 ER 图源文件和逐字段数据字典。单机数据库与 C/S 服务端数据库是两套独立结构，分别建库，不能混用脚本。

本次测试与界面验证结果见 [验证记录](VALIDATION.md)。

## 提交文件

| 文件 | 用途 |
|---|---|
| [sqlite/schema.sql](sqlite/schema.sql) | **主交付脚本**：单机 SQLite 全部表、索引、约束、admin、角色、基础菜单及关联数据；支持版本 1 升级到版本 2 |
| [LOCAL_ER.md](LOCAL_ER.md) | 单机库完整 ER 图与全部字段、主外键、唯一约束、默认值和可空性 |
| [LOCAL_ER.mmd](LOCAL_ER.mmd) | 单机 ER 图 Mermaid 源文件，可用于报告排版 |
| [LOCAL_ER.svg](LOCAL_ER.svg) | 单机完整字段及外键矢量图，可直接用浏览器打开、放大或插入报告 |
| [SERVER_ER.md](SERVER_ER.md) | C/S 服务端完整 ER 图与数据字典 |
| [SERVER_ER.mmd](SERVER_ER.mmd) | 服务端 ER 图 Mermaid 源文件 |
| [SERVER_ER.svg](SERVER_ER.svg) | 服务端完整字段及外键矢量图 |
| [server_sqlite.sql](server_sqlite.sql) | 服务端 SQLite 空库建表脚本，由 SQLAlchemy 模型生成 |
| [server_postgresql.sql](server_postgresql.sql) | 服务端 PostgreSQL 空库建表脚本，包含循环外键的后置建立语句 |

SVG 文件可离线查看，箭头从外键字段指向被引用字段；完整基数与约束以 Mermaid 图和数据字典为准。ER 文档中的 Mermaid 代码块可在支持 Mermaid 的 Markdown 阅读器或 GitHub 中查看。完整图包含全部表字段和实际外键；表之间没有外键的逻辑引用单独说明，不画成数据库强制约束。

## 单机库初始化与升级

Qt 首次启动自动建表；旧版数据库在启动时自动升级为版本 2。原有用户、数据集、标注、模型、任务和历史记录均保留，无需删除 `storage`。

`cpp/database.qrc` 将本目录 `sqlite/schema.sql` 嵌入可执行文件。Qt 与独立建库使用同一份 SQL，修改脚本后必须重新编译程序。

独立初始化演示库，在项目根目录执行：

```powershell
.\.venv\Scripts\python.exe scripts/init_local_database.py --database cache/submission_demo.sqlite
```

也可直接使用 SQLite 客户端：

```text
sqlite3 cache/submission_demo.sqlite
.read database/sqlite/schema.sql
PRAGMA foreign_key_check;
PRAGMA integrity_check;
```

脚本包含事务，可重复执行；不删除业务表。升级已有数据库前先关闭程序并备份整个 `storage` 目录。Python 初始化工具拒绝降级高于版本 2 的数据库；直接执行 SQL 时应先自行核对 `PRAGMA user_version`。启动时遗留运行任务的恢复由 Qt 完成，独立建表脚本不改变任务状态。

## admin、角色与基础菜单

| 基础数据 | 内容 |
|---|---|
| 默认操作者 | `admin` |
| 角色 | `admin`（管理员）、`member`（实验成员） |
| 本机功能菜单 | 图像标注、模型训练、模型推理、模型量化、INT8 推理、数据档案 |
| 服务器功能菜单 | 数据与模型、远程计算、协作标注 |
| 系统菜单 | 系统基础数据：查看角色、基础菜单、用户角色关联、角色菜单关联 |
| 用户与角色 | `user_roles`，用户与角色多对多，组合唯一 |
| 角色与菜单 | `role_menus`，角色与菜单多对多，组合唯一 |

管理员关联全部 10 项菜单配置；实验成员关联 9 项业务菜单。旧有普通操作者在升级时分配实验成员角色，新操作者创建时也自动分配该角色。`admin` 被分配管理员角色。数据库结构初始化及默认关联可重复执行，不产生重复记录。

在“数据档案”选择或输入 `admin`，点击“保存 / 切换操作者”，顶部“系统”菜单提供四类基础数据的只读查询。其他操作者同样可以通过“数据档案”查看业务记录和基础数据。顶部“功能”菜单实时从 `menus → role_menus → user_roles` 查询构建，并跳转到对应的本机或服务器页面；刷新按钮重新读取菜单。

本机操作者用于记录实验归属和配置功能入口，可以直接切换，不是密码登录或访问控制边界。菜单角色不替代服务器鉴权；C/S 身份、管理员权限和密码继续由现有服务端负责。此脚本不会创建服务器密码或远程登录会话。

角色名称只保存在 `roles`，菜单名称与页面配置只保存在 `menus`，两张关联表只保存外键和代理主键，避免在关联记录中重复角色或菜单属性。唯一约束防止重复关联，外键保证引用有效。业务表中的参数、事件和报告 JSON 是实验快照；`detections.label` 保留当时模型输出标签，不能将这些快照字段误认为独立的类别字典。

## 服务端结构与管理员

服务端 ER 图、SQL 与 `server/db.py` 保持对应。服务端现有 `users.role` 使用 `admin` / `member`，与本机库的角色关联表相互独立；服务器菜单不是服务端鉴权依据。

服务端 SQL 只用于空库，包含 `schema_version=1` 和 `bottle` 类别基础数据。时间、状态等 Python ORM 默认值由服务端应用写入，脚本不伪造为 SQL 默认值。建库后，按 [SERVER.md](../docs/SERVER.md) 配置同一数据库连接，再创建实际可登录的管理员：

```powershell
.\.venv\Scripts\python.exe -m server.admin --username admin --role admin
```

按控制台提示输入并确认密码，密码由原有服务端逻辑进行哈希保存。服务端不会使用本机操作者信息自动登录。

## 更新 ER 图与服务端 SQL

```powershell
# 仅更新单机 ER 图与数据字典；只使用 Python 标准库
.\.venv\Scripts\python.exe scripts/export_database_docs.py
# 同时生成两套 ER 图和服务端 SQLite / PostgreSQL SQL；需要 requirements/api.txt
.\.venv\Scripts\python.exe scripts/export_database_docs.py --include-server
```

生成器在内存 SQLite 中执行脚本并读取实际字段、唯一索引和外键，不读取个人业务数据库。PostgreSQL 文件按现有 SQLAlchemy 模型编译导出；实际 PostgreSQL 部署仍需在目标环境验证。
