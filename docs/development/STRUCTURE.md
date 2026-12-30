# 目录用途与清理记录

## 当前结构

```text
bottle/
├── README.md                    项目入口
├── run.bat / run_server.bat      桌面端、服务端启动入口
├── build_cpp.ps1                 Qt 编译与部署
├── compose.yaml                 Docker Compose 启动配置
├── backend/                     Python 算法、工作进程与 LabelMe 配置
├── requirements/                算法、标注、API 和服务端依赖清单
├── deploy/                      服务端 Dockerfile
├── cpp/                         Qt C++ 源码、资源与原生测试
├── server/                      远程服务、后台任务及服务端测试
├── scripts/                     准备数据、命令行训练、建库与验证工具
├── tests/                       Python 回归测试
├── database/                    ER 图、字段字典和独立 SQL 交付材料
├── docs/                        项目说明
│   ├── requirements/            模块需求
│   ├── validation/              历史验证记录
│   └── development/             开发、上传、隐私与目录说明
├── LICENSES/                    第三方许可证
├── THIRD_PARTY_NOTICES.md        第三方版权说明
├── bin/                         已部署程序及 Qt 运行库（本地生成）
├── build/                       当前 CMake 构建目录（本地生成）
├── .venv/                       已安装的 Python 环境（本地生成）
├── .ultralytics/                本机算法配置与字体缓存（本地生成）
├── datasets/ / models/          本地数据集与初始权重
├── storage/ / server_storage/   单机及服务器业务数据库和文件
├── runs/ / evidence/            实验输出与验收材料
└── cache/                       可再生成的缓存，包含离线数据下载包
```

Qt 与服务端从项目根目录通过 `python -m backend.train_worker` 等命令调用算法模块。日常从根目录运行 `run.bat`，服务端仍可运行 `run_server.bat` 或 `docker compose up -d --build`。

## 2026-12-30 清理

- 16 份散落在根目录的说明、需求与历史验证文档移入 `docs/`，同步更新 Markdown 链接、桌面帮助菜单及服务端启动提示。
- 删除过时的 `build-before-migration/` 和失败尝试留下的 `build-unicode-attempt/`，保留当前 `build/` 和可直接启动的 `bin/`。
- 删除上一轮检查产生的 `cache/review_*`、临时 SVG 渲染程序、图像预览和演示 SQLite 文件。
- 根目录 `Ultralytics/` 的三个文件均与 `.ultralytics/Ultralytics/` 对应文件逐一比对哈希一致，删除重复目录；保留正在使用的隐藏配置和字体副本。
- 删除已失效的 `MIGRATION.local.md`，当前路径与构建方式以主 README 和安装文档为准。
- 清理项目自身的 `__pycache__`，保留虚拟环境中的已安装依赖。

数据集、模型、业务数据库、训练输出、历史证据、第三方许可证和 Git 历史均保留。`cache/coco128.zip` 是准备演示数据可直接复用的离线下载包，继续保留。

整理后已重新编译部署；Python 35 项、Qt 数据库 10 项、Qt 原生功能 15 项回归测试全部通过。文档本地链接检查通过。隐私检查工具已支持尚未暂存的文件移动，检查暂存区时仍读取原始 Git 索引内容。

## 后续维护

修改 C++ 后运行 `build_cpp.ps1`，仅使用默认 `build/` 目录。启动程序继续使用根目录 `run.bat`。数据库图和 SQL 继续在 `database/` 提交，更新方法见该目录说明。其余文档从 [文档索引](../README.md) 进入。
