# Getting started

## Windows 安装

需要 Python 3.10+（此前测试环境为 3.13）、Qt 6.5+ Widgets/Test/Sql（含 QSQLITE 驱动）、CMake 3.21+、Ninja 和匹配 Qt 的 MinGW 工具链。以下命令在项目目录执行，首次安装和下载需要网络：

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements/ml.txt
python -m venv .labelme
.\.labelme\Scripts\python.exe -m pip install -r requirements/labelme.txt
.\.venv\Scripts\python.exe scripts/prepare_dataset.py
.\.venv\Scripts\python.exe -c "from ultralytics import YOLO; YOLO('models/yolo11n.pt')"
```

`scripts/prepare_dataset.py` 下载 COCO128 并筛选 bottle；该数据源仅有 6 张含瓶子的图片，适合流程演示，不能用于评估实际精度。使用自己的数据时，保持 YOLO 图片/标签目录结构，在 Qt 中选择对应 data.yaml。

构建时将下面工具链示例改成自己的安装路径：

```powershell
powershell -ExecutionPolicy Bypass -File build_cpp.ps1 -QtPrefix 'D:/Qt/6.12.0/mingw_64' -CompilerBin 'D:/Tools/mingw64/bin'
.\run.bat
```

Qt 中第 1 页为 LabelMe，第 2 页训练，第 3 页普通推理，第 4 页量化，第 5 页 INT8 推理。LabelMe 独立窗口保存 JSON 后，回 Qt 同步标签。训练后使用产生的 best.pt；量化后使用 model.int8.onnx。

第 6 页“数据与历史”管理操作者、数据登记和业务查询。SQLite 首次启动时自动创建在 storage/bottle_lab.sqlite；详见 [DATABASE.md](DATABASE.md)。

顶部“部署模式”可切换 C/S。远程功能与凭据配置见 [DEPLOYMENT.md](DEPLOYMENT.md)；Windows 程序包已附 Qt 运行库，远程计算仅需服务器安装 Python 依赖。

`scripts/train_improved.bat` 支持可选 data.yaml 参数，默认使用准备好的小型数据集。训练代码含 bottle-transfer 单类权重迁移方案；小数据集训练不保证提升精度。INT8 可能缩小体积但速度更慢，应查看本机报告。

## 测试

```powershell
.\.venv\Scripts\python.exe -m unittest discover -s tests -v
.\.venv\Scripts\python.exe tests/test_bottle_transfer.py
$env:QT_QPA_PLATFORM='offscreen'
.\bin\BottleLabTests.exe
python scripts/privacy_check.py
```

迁移回归测试需要先下载 models/yolo11n.pt。官方 LabelMe 窗口测试在安装其依赖后单独运行 `tests/labelme_real_smoke.py`。单机数据库版的自动化测试与真实模型运行范围见 [VALIDATION.md](validation/VALIDATION.md)。

