# 服务器与远程接口

项目包含 FastAPI 服务、SQLAlchemy 业务数据库、后台计算队列、原生 Qt 远程界面和参考 Python 客户端。Qt 可切换单机与 C/S，配置步骤见 [DEPLOYMENT.md](DEPLOYMENT.md)。

## 功能与架构

```text
参考客户端 / 后续 Qt 客户端
        │ HTTP(S) + Bearer 登录会话
        │ WebSocket 实时事件（可按游标重放）
        ▼
FastAPI → SQLAlchemy → PostgreSQL（部署）/ SQLite（本机测试）
        │
        ├── 图片、标注版本、用户、模型、任务、指标、检测结果
        └── 单 Worker 队列 → 已有训练 / 推理 / 量化 Python 程序
```

服务器以共享工作空间为边界：已登录成员可读工作空间内的数据、模型和任务；管理员创建/禁用用户、上传可信模型；成员可上传图片、标注和提交任务。任务只有提交者或管理员能停止。第一版不提供多租户隔离或按项目授权。

## 本机启动

在项目根目录执行。可以复用单机版 .venv，也可为服务器单独建立虚拟环境。

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements/server.txt
.\.venv\Scripts\python.exe -m server.admin --username admin
.\.venv\Scripts\python.exe -m uvicorn server.app:create_app --factory --host 127.0.0.1 --port 8000 --workers 1
```

管理员创建命令会隐藏输入密码并要求确认，密码至少 12 字符；没有默认密码，也不把密码作为命令行参数。首次运行自动建立版本 1 的服务端表结构。接口文档：`http://127.0.0.1:8000/docs`；健康检查：`http://127.0.0.1:8000/health`。

本机默认数据库和文件位于 server_storage，独立于 Qt 的 storage/bottle_lab.sqlite。不自动迁移或同步单机数据。

## PostgreSQL + Docker Compose

```powershell
python scripts/init_server_env.py
docker compose up -d --build
docker compose exec api python -m server.admin --username admin
```

init_server_env.py 生成随机数据库密码到被忽略的 .env，不输出密码，不覆盖已有文件。Compose 使用 PostgreSQL 17，数据库不映射宿主机端口；API 默认仅绑定宿主机 127.0.0.1:8000。两个命名卷分别保存 PostgreSQL 和服务端业务文件。

多机使用时通过 HTTPS 反向代理暴露 API，代理必须支持 WebSocket Upgrade 和足够的上传限额/读取超时。客户端使用服务器域名连接。不要直接让客户端连接 PostgreSQL，不把访问令牌放进 URL，也不要把未经 TLS 保护的登录接口直接暴露到公网。

**必须保持 --workers 1，且不能启动多个共享同一数据目录的 API 副本。** 当前队列和调度器在同一服务进程中，文件锁会拒绝第二个实例；不是分布式 Worker 系统。

## 配置

| 环境变量 | 用途 |
|---|---|
| BOTTLE_SERVER_DATA | 服务器私有文件目录，默认 server_storage |
| BOTTLE_DATABASE_URL | SQLAlchemy URL；留空使用私有目录中的 SQLite，部署可设为 postgresql+psycopg 驱动 URL |
| BOTTLE_WORKER_PYTHON | 具有 YOLO / ONNX 依赖的 Python 可执行文件，默认服务器当前 Python |
| BOTTLE_DEVICE | 服务器允许的计算设备，默认 cpu；需要 GPU 时由管理员设置，例如 0 |

数据库 URL 可能含密码，仅在服务器私有环境中配置。GPU 运行与相应容器配置不在本次实测范围。

## API 概览

除健康检查、接口文档和登录外，API 都需要 `Authorization: Bearer <登录返回的会话>`。登录会话仅返回一次原文，数据库保存摘要，有效期默认 8 小时；退出或禁用用户会撤销会话。

| 方法与地址 | 作用 |
|---|---|
| POST /api/auth/login、POST /api/auth/logout、GET /api/auth/me | 登录、退出、当前用户 |
| POST /api/users、GET /api/users、POST /api/users/{id}/disable | 创建、查询、禁用用户 |
| GET /api/categories | 数据库中的类别；当前仅 0: bottle |
| POST /api/datasets、GET /api/datasets | 创建与查询数据集 |
| POST /api/datasets/{id}/images?split=train | multipart 上传图片，可选 train / val / test |
| GET /api/datasets/{id}/images | 分页图片清单、上传者、尺寸、标注版本 |
| POST /api/images/{id}/claim、DELETE /api/images/{id}/claim | 领取、续期或释放标注任务 |
| GET /api/images/{id}/annotation-package | 图片下载编号、哈希、LabelMe JSON 和当前版本 |
| PUT /api/images/{id}/annotation | 提交 expected_revision 与 shapes |
| GET /api/images/{id}/annotations | 查询历史版本及实际提交用户 |
| POST /api/models、GET /api/models | 管理员上传可信 PT/自包含 ONNX；查询模型 |
| GET /api/files/{id} | 认证下载图片、模型或结果图 |
| POST /api/jobs、GET /api/jobs、GET /api/jobs/{id} | 提交与查询任务 |
| POST /api/jobs/{id}/stop | 停止排队/运行中的任务 |
| GET /api/jobs/{id}/snapshot | 查看提交时固定的图片、标注版本和指纹 |
| GET /api/jobs/{id}/metrics | 分页训练 loss / P / R / mAP 等指标 |
| GET /api/jobs/{id}/frames | 分页结果图编号、耗时和检测框 |
| GET /api/jobs/{id}/quantization-report | 量化方法、校准记录、大小与耗时 |
| GET /api/jobs/{id}/events?after=0 | 按事件编号读取日志和结构化事件 |
| WS /api/jobs/{id}/ws?after=0 | 实时事件与历史重放，认证放在握手 Header |

分页默认返回 100 或 200 条，limit 上限 500；events 用 after 游标，其余列表用 offset。字段细节和完整请求示例以运行时 OpenAPI /docs 为准。

## 标注协作

领取标注默认有效 15 分钟，同一用户可重复领取续期。提交必须同时满足：领取者是当前用户、领取未过期、expected_revision 等于服务器当前版本。否则返回 409，客户端应重新加载，不能静默覆盖。

支持 bottle 的矩形与多边形；坐标必须有限且位于原图范围，多边形转换成外接框。空 shapes 表示明确保存负样本，与“从未标注”不同。服务器保留每个版本的标注用户、LabelMe 数据和框坐标。

参考客户端支持下载到本地供 LabelMe 编辑，然后回传：

```python
from getpass import getpass
from server.client import RemoteClient

client = RemoteClient('http://127.0.0.1:8000')
client.login('admin', getpass('Password: '))
try:
    # image_id 替换为图片列表返回的真实编号。
    package = client.checkout_annotation(image_id, 'annotation_cache')
    # 在本机 LabelMe 打开 package['image']，编辑并保存对应 JSON。
    # 长时间编辑时再次 POST claim 续期；确认版本未变后提交。
    result = client.save_labelme(image_id, package['json'], package['expected_revision'])
finally:
    client.close()
```

本段是分步操作示例，不会自动等待 LabelMe 保存。client 不把令牌存入本地文件。Qt 已提供登录窗口、缓存目录、LabelMe 启动和回传按钮。

## 训练、推理与量化

任务请求示例（编号须替换）：

```json
{"kind":"training","model_id":1,"dataset_id":1,"epochs":1,"batch":2,"imgsz":160,"device":"cpu"}
```

kind 支持 training / inference / quantization / int8_inference。推理来源通过 image_ids，或 dataset_id 中的 val 图片指定；不接受客户端文件路径、摄像头编号、shell 命令或任意 Python 参数。远程版本第一版只支持图片，尚未接入视频上传与客户端摄像头流。

训练与量化在**提交时**把图片编号、哈希、标注版本和框固定到任务 snapshot。排队期间即使有人修改标注，本任务仍使用原版本。开始运行后，Worker 从服务器文件副本生成 YOLO 数据目录，再调用现有工作程序；不会在 HTTP 请求里同步训练。

队列顺序执行，一个任务失败不会阻塞后续任务。断开 HTTP/WebSocket 不取消任务；重连时传最后收到的事件 id。任务终结后会发送 job_status 并关闭 WebSocket。排队取消立即生效；运行取消先发 stdin stop，3 秒不响应则结束进程树。

正常完成要求工作进程退出码为 0，收到 done 且没有 error。服务器启动时把遗留 running 标记 interrupted；queued 保留并继续排队。不会自动续训中断任务。任务输出模型登记父模型、产生任务和文件编号；推理帧与检测框单独入库。

## 文件与安全边界

- 图片/模型按 SHA256 管理，API 仅返回编号或下载地址。业务库、会话、日志和文件均不进入源码包。
- 上传文件上限默认 200 MiB，图片支持 JPEG/PNG/BMP/WEBP，最大 4000 万像素。请求体有流式总量限制。
- **仅管理员可以上传模型。PT 权重必须来自可信来源**，其反序列化可能执行代码；成员不能上传任意权重来触发服务器加载。ONNX 拒绝外部数据引用，INT8 状态检查真实权重与量化节点。
- 服务器 Worker 环境会移除 BOTTLE 配置变量，不把数据库连接配置传给计算子进程。普通日志和事件中的项目/存储路径转换成占位符；完整内部日志保留在私有目录用于排障。
- 目前不提供远程删除接口、密码重置、独立文件垃圾回收或对象存储。备份时停止服务，备份 PostgreSQL 与 server_data，两者必须配套。
- 不与 Qt 单机业务库共用表；当前服务端 schema_version 为 1。以后升级需编写显式迁移，不靠 create_all 修改已有列。

## 验证

```powershell
.\.venv\Scripts\python.exe -m unittest discover -s server/tests -v
.\.venv\Scripts\python.exe scripts/server_smoke.py
```

server_smoke.py 需要本地示例 datasets/bottle 与 models/yolo11n.pt，会启动回环服务器、创建临时测试用户并依次运行四类真实计算任务，密码不输出。结果写入被忽略的 server_storage。

PostgreSQL 同一套接口测试可通过私有环境变量 BOTTLE_TEST_DATABASE_URL 运行：测试创建随机隔离 schema，结束后只删除该 schema。仓库提供 SQLite/PostgreSQL 的 GitHub Actions 配置，但本次未推送或触发 Actions。当前电脑 Docker daemon 未启动，不能声称 PostgreSQL 容器已完成部署验收。

本次实测结果见 [SERVER_VALIDATION.md](validation/SERVER_VALIDATION.md)。

实现参考：[FastAPI WebSocket](https://fastapi.tiangolo.com/advanced/websockets/)、[SQLAlchemy PostgreSQL](https://docs.sqlalchemy.org/en/20/dialects/postgresql.html)、[SQLAlchemy SQLite](https://docs.sqlalchemy.org/en/20/dialects/sqlite.html)。
