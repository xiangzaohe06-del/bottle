# 单机数据库版

主程序使用 Qt SQL 的 QSQLITE 驱动，无需安装数据库服务器。启动时自动创建数据库并执行版本 2 建表事务；版本 1 保留业务数据自动升级。

完整提交材料见 [数据库设计与交付说明](../database/README.md)：包含独立 SQL、admin / 角色 / 基础菜单数据、完整 ER 图及逐字段数据字典。程序通过 Qt 资源读取同一份 SQL，避免文档与实际建表结构分叉。

## 使用方式

1. 在第 6 页“数据与历史”填写操作者名称并保存。名称用于记录归属，不是登录账户，也没有密码。
2. 点击“登记数据集 / 图片目录”，选择标准 YOLO 数据集根目录或普通图片目录，填写来源/描述。第 1 页导入图片目录时也会自动登记。
3. 使用 LabelMe 编辑并保存，关闭后同步。标签有变化时新增数据版本，记录本次同步提交者；导入的历史标注不冒认为当前用户制作。
4. 正常使用训练、推理、量化页面，任务会自动入库。训练与校准先复制 train/val 图片和标签，再验证并使用这份冻结数据。
5. 第 6 页选择数据集、版本、图片、标注框、任务、指标、模型、量化报告、推理帧或检测框查看。点击一行可查看详细 JSON；搜索针对最近 500 条记录。
6. 选择模型记录，点击“使用选中的数据集 / 模型”，可把保存的模型副本填入推理页。数据集按钮使用原始 data.yaml，原目录删除后需先恢复配置和数据。

数据集中当前仅支持 bottle 类，YOLO 类别编号为 0。普通图片目录登记为 unassigned；如需训练，先按 images/train、images/val 与对应 labels 目录整理。

## 存储位置

```text
项目目录/
├── storage/
│   ├── bottle_lab.sqlite      # 业务数据
│   ├── bottle_lab.sqlite-wal  # 运行时事务日志，可能存在
│   ├── bottle_lab.sqlite-shm  # 运行时共享索引，可能存在
│   ├── instance.lock          # 单实例锁
│   └── assets/                # 图片、结果图、模型的 SHA256 命名副本
└── runs/
    └── 本次任务/
        ├── dataset_snapshot/  # 训练/量化实际使用的图片、标签、YAML、清单
        └── 其他结果文件
```

数据库保存用户、参数、指标、标注坐标、原始 LabelMe JSON（去除重复的 imageData）、检测结果和关联编号。大文件保存为 assets 中的文件副本，数据库记录相对路径与 SHA256，而不是 BLOB。原始路径作为本机追溯信息保存在私有数据库中。

图片字节、YOLO 标签或 LabelMe JSON 有变化时形成新版本；内容完全相同的重复登记不新增版本。首位登记者为上传者，submitted_by 仅表示本次标注同步提交者，不能证明实际编辑者身份。

## 主要表与关系

| 表 | 保存内容 |
|---|---|
| users / categories | 本机操作者、类别 |
| roles / menus | 角色、基础菜单与对应页面配置 |
| user_roles / role_menus | 用户角色、角色菜单的多对多关联 |
| datasets | 数据集名称、来源目录、上传者、描述 |
| dataset_versions | 内容指纹、登记人、同步提交者、清单、时间 |
| dataset_images / annotations | 版本图片、分区、尺寸、哈希、YOLO 框、LabelMe JSON |
| tasks | 任务类型、操作者、数据版本、输入/输出模型、请求与实际训练参数、状态、输出路径 |
| training_metrics | 按轮次/批次保存 loss、Precision、Recall、mAP 等指标 |
| models | 模型文件副本、格式、大小、哈希、产生任务、父模型 |
| quantization_reports | 量化方法、校准图片及哈希、体积、耗时、限制 |
| inference_frames / detections | 每张图片/每帧的耗时、结果图和各个检测框 |
| task_events / audit_logs | 任务事件、数据登记与任务操作记录 |

关联链：数据版本 → 训练任务 → 输出模型 → 推理或量化任务 → 逐帧结果与检测框。推理参数通过任务编号关联；量化预览同样保存逐帧结果。模型格式/来源与性能记录通过模型和任务关联查询，不能将模型执行耗时当作完整应用 FPS。

训练配置在 on_train_start 时保存实际生效参数。训练指标按任务、阶段、轮次和批次唯一保存，同一轮最终验证事件更新该轮值，避免重复行。

## 可靠性与部署

- 启用外键、WAL、FULL 同步与事务；非法标注或检测框使本次业务事务回滚。
- 操作使用参数化 SQL；历史查询只允许固定表名，详情只读。
- 同一项目只允许一个应用实例写入，避免启动第二个实例误恢复正在运行的任务。
- 启动时将上次遗留 running 任务标为 interrupted，不伪装完成，也不自动续训。
- 数据库保存失败会明确提示，并停止计算任务；已写入的部分结果保留供排查。
- 图片/模型副本按哈希去重。事务失败时可能留下未引用文件，第一版不自动删除，以免误删业务资料。
- 数据库、文件副本、日志和运行输出默认均由 .gitignore 与隐私检查排除。不要强制上传这些文件。

备份时先停止任务并退出程序，再复制整个 storage 目录；需要保留完整训练目录和可复现实验时，同时备份 runs 和原始数据集。不要仅在程序运行期间复制 .sqlite 主文件。

本页说明单机模式。C/S 认证、协作标注和远程任务由独立服务端提供，见 DEPLOYMENT.md。单机库不自动跨机器同步，不自动恢复训练；LocalStore 继续负责本机业务持久化。

## 构建与检查

Qt 需安装 Sql 模块及 SQLite 驱动。build_cpp.ps1 会部署 Qt6Sql.dll 和 sqldrivers/qsqlite.dll。安装与构建见 GETTING_STARTED.md。

```powershell
$env:QT_QPA_PLATFORM='offscreen'
$env:BOTTLE_TEST_PYTHON=(Resolve-Path '.venv/Scripts/python.exe').Path
$env:BOTTLE_TEST_ROOT=(Get-Location).Path
.\bin\BottleLabDatabaseTests.exe
.\bin\BottleLabTests.exe
.\.venv\Scripts\python.exe -m unittest discover -s tests -v
```

数据库测试包含实际 SQLite 写入与真实 QProcess 通信，但其中的模型输出使用合成测试数据；真实训练/推理/量化的结果另行记录，不能用合成测试代替精度评估。
