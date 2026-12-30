# 数据库交付与桌面界面验证

日期：2026-12-28。Windows、Qt 6.12 / MinGW、Python 3.13。

| 检查 | 结果 | 范围 |
|---|---|---|
| Python 回归 | 33 项通过 | 原有 29 项与新增 4 项 SQL 初始化、升级、版本保护、完整 ER 对照检查 |
| Qt 数据库与菜单 | 10 项通过 | 原有业务数据库测试，以及 admin / member 默认菜单、菜单跳转、系统数据查询、关于窗口、界面栏位与外键检查 |
| Qt 本机功能 | 15 项通过 | 标注桥接、结构化事件、训练指标、推理显示与停止/失败处理 |
| Qt 远程客户端 | 13 项通过、1 项跳过 | 模式切换、页面布局、登录与协作标注等；未启用真实 CPU 训练/INT8 集成项 |
| 独立建库 | 通过 | 使用交付 SQL 在隔离演示库建表、初始化基础数据并完成完整性检查 |
| ER 导出 | 通过 | 单机 18 表 / 23 外键，服务端 16 表 / 23 外键；包含 Mermaid、SVG 和完整数据字典 |
| 离屏界面与矢量图 | 已检查 | 标注页面菜单栏、工具栏、状态栏、版权，以及完整 ER 图字段可读性 |
| Windows 构建部署 | 通过 | 使用 build_cpp.ps1，在中文项目路径与 Windows PowerShell 5.1 下编译并部署 Studio 程序 |

测试数据库与截图保存在临时目录或被 Git 忽略的 cache / evidence，不写入真实业务库。默认 admin 是可切换的本机操作者，服务器账号仍由服务端控制台独立创建。

服务端 SQLite SQL 已实际在内存库执行；PostgreSQL SQL 由现有 ORM 模型编译生成，本轮未运行实际 PostgreSQL 服务。既有真实训练、推理和量化记录继续参见 [单机验证](../docs/validation/VALIDATION.md)、[服务端验证](../docs/validation/SERVER_VALIDATION.md)和 [Qt 远程验证](../docs/validation/REMOTE_VALIDATION.md)。
