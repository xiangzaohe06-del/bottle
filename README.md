# Bottle Lab

基于 **Qt 6 / C++17 + Python** 的瓶子目标检测桌面应用，集成标注、训练、推理和 INT8 量化，适合课堂实验与学习。

## 主要功能

- **图片标注**：启动官方 LabelMe，保存 JSON 并同步为 YOLO 标签。
- **模型训练**：使用 YOLO11n，实时显示进度、日志、损失与验证指标。
- **目标检测**：支持 PT / ONNX 模型，显示检测图片、目标框与置信度。
- **INT8 量化**：导出并量化 ONNX 模型，查看体积、耗时及推理结果。
- **单机数据库**：SQLite 保存操作者、数据与标注版本、训练参数与指标、模型和逐帧推理结果，提供历史查询。
- **双模式部署**：Qt 可切换单机 / C/S，支持服务器登录、远程数据与标注、后台任务及实时结果。

C++ 通过 QProcess 启动 Python，使用 JSONL 事件实时更新界面。

界面采用暖纸色、苔绿与留白组成的日式工作室风格，见 [界面设计说明](docs/UI_DESIGN.md)。

## 快速开始

1. 安装 Python、Qt 6 和匹配的编译工具链。
2. 安装依赖，准备数据集与初始权重。
3. 编译项目，运行 `run.bat`。

具体命令见 [安装与运行](docs/GETTING_STARTED.md)。

桌面源码在 `cpp/`，算法和标注配置在 `backend/`，远程服务在 `server/`。安装依赖见 `requirements/`，数据准备及命令行训练见 `scripts/`，初始权重存放在 `models/`。

## 更多说明

完整目录见 [文档索引](docs/README.md)，项目文件的用途见 [目录说明](docs/development/STRUCTURE.md)。

- [项目介绍与技术架构](docs/PROJECT_OVERVIEW.md)
- [单机数据库使用与表结构](docs/DATABASE.md)
- [完整 ER 图、SQL 建表与基础数据](database/README.md)
- [服务器部署与远程 API](docs/SERVER.md)
- [Qt 模式配置与远程使用](docs/DEPLOYMENT.md)
- [GitHub 上传与隐私保护](docs/development/GITHUB_UPLOAD.md)
- [隐私审查范围](docs/development/PRIVACY_REVIEW.md)
- [第三方组件与许可证](THIRD_PARTY_NOTICES.md)

源码不包含数据、模型、虚拟环境或运行记录。演示数据较小，不代表实际检测精度；INT8 是否加速需以本机测试为准。
