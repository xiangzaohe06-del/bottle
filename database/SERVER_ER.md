# C/S 服务端完整 ER 图与数据字典

由 `scripts/export_database_docs.py` 根据实际结构生成，共 16 张表、23 条外键关系。

建表来源：`server/db.py`。PK 为主键，FK 为外键，UK 为单列唯一键；复合唯一约束在数据字典中列出。关系表示数据库约束，业务上传来源等非外键引用不会伪画成外键。

```mermaid
erDiagram
    annotations {
        INTEGER id PK
        INTEGER image_id FK
        INTEGER revision
        INTEGER annotator_id FK
        JSON labelme
        JSON boxes
        VARCHAR_40_ created
    }
    assets {
        INTEGER id PK
        VARCHAR_64_ sha256 UK
        TEXT path
        VARCHAR_100_ media_type
        INTEGER size
        INTEGER uploader_id FK
    }
    audit {
        INTEGER id PK
        INTEGER actor_id FK
        VARCHAR_50_ action
        INTEGER entity_id
        VARCHAR_40_ created
    }
    categories {
        INTEGER id PK
        VARCHAR_80_ name UK
    }
    datasets {
        INTEGER id PK
        VARCHAR_120_ name
        TEXT description
        INTEGER uploader_id FK
        VARCHAR_40_ created
    }
    detections {
        INTEGER id PK
        INTEGER frame_id FK
        VARCHAR_30_ label
        FLOAT confidence
        JSON xyxy
    }
    frames {
        INTEGER id PK
        INTEGER job_id FK
        VARCHAR_40_ stage
        INTEGER frame_index
        INTEGER file_id FK
        INTEGER width
        INTEGER height
        FLOAT inference_ms
        FLOAT end_to_end_ms
    }
    images {
        INTEGER id PK
        INTEGER dataset_id FK
        INTEGER asset_id FK
        INTEGER uploader_id FK
        VARCHAR_160_ filename
        VARCHAR_20_ split
        INTEGER width
        INTEGER height
        INTEGER revision
        INTEGER claim_user FK
        INTEGER claim_expires
    }
    job_events {
        INTEGER id PK
        INTEGER job_id FK
        VARCHAR_50_ kind
        JSON payload
        VARCHAR_40_ created
    }
    jobs {
        INTEGER id PK
        VARCHAR_30_ kind
        INTEGER owner_id FK
        INTEGER model_id FK
        INTEGER dataset_id FK
        JSON parameters
        JSON snapshot
        VARCHAR_20_ status
        BOOLEAN stop_requested
        VARCHAR_40_ created
        VARCHAR_40_ started
        VARCHAR_40_ finished
        INTEGER exit_code
        TEXT error
        JSON summary
    }
    login_sessions {
        VARCHAR_64_ digest PK,UK
        INTEGER user_id FK
        INTEGER expires
    }
    metrics {
        INTEGER id PK
        INTEGER job_id FK
        VARCHAR_30_ stage
        INTEGER epoch
        INTEGER batch
        JSON values
    }
    models {
        INTEGER id PK
        VARCHAR_160_ name
        INTEGER asset_id FK
        VARCHAR_10_ format
        BOOLEAN int8
        INTEGER parent_id FK
        INTEGER job_id FK
        INTEGER uploader_id FK
        VARCHAR_40_ created
    }
    quantization_reports {
        INTEGER id PK
        INTEGER job_id FK,UK
        JSON report
    }
    schema_version {
        INTEGER id PK
    }
    users {
        INTEGER id PK
        VARCHAR_80_ username UK
        TEXT password_hash
        VARCHAR_20_ role
        BOOLEAN enabled
        VARCHAR_40_ created
    }
    users ||..o{ annotations : "annotator_id"
    images ||..o{ annotations : "image_id"
    users ||..o{ assets : "uploader_id"
    users ||..o{ audit : "actor_id"
    users ||..o{ datasets : "uploader_id"
    frames ||..o{ detections : "frame_id"
    assets ||..o{ frames : "file_id"
    jobs ||..o{ frames : "job_id"
    users |o..o{ images : "claim_user"
    users ||..o{ images : "uploader_id"
    assets ||..o{ images : "asset_id"
    datasets ||..o{ images : "dataset_id"
    jobs ||..o{ job_events : "job_id"
    datasets |o..o{ jobs : "dataset_id"
    models ||..o{ jobs : "model_id"
    users ||..o{ jobs : "owner_id"
    users ||..o{ login_sessions : "user_id"
    jobs ||..o{ metrics : "job_id"
    users ||..o{ models : "uploader_id"
    jobs |o..o{ models : "job_id"
    models |o..o{ models : "parent_id"
    assets ||..o{ models : "asset_id"
    jobs ||..o| quantization_reports : "job_id"
```

## 完整字段与约束

### `annotations`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `image_id` | INTEGER | FK | 否 | — |
| `revision` | INTEGER | — | 否 | — |
| `annotator_id` | INTEGER | FK | 否 | — |
| `labelme` | JSON | — | 否 | — |
| `boxes` | JSON | — | 否 | — |
| `created` | VARCHAR(40) | — | 否 | — |

唯一约束：`image_id, revision`。

外键：`annotator_id` → `users.id`，删除策略 `NO ACTION`。

外键：`image_id` → `images.id`，删除策略 `NO ACTION`。

### `assets`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `sha256` | VARCHAR(64) | UK | 否 | — |
| `path` | TEXT | — | 否 | — |
| `media_type` | VARCHAR(100) | — | 否 | — |
| `size` | INTEGER | — | 否 | — |
| `uploader_id` | INTEGER | FK | 否 | — |

唯一约束：`sha256`。

外键：`uploader_id` → `users.id`，删除策略 `NO ACTION`。

### `audit`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `actor_id` | INTEGER | FK | 否 | — |
| `action` | VARCHAR(50) | — | 否 | — |
| `entity_id` | INTEGER | — | 否 | — |
| `created` | VARCHAR(40) | — | 否 | — |

外键：`actor_id` → `users.id`，删除策略 `NO ACTION`。

### `categories`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `name` | VARCHAR(80) | UK | 否 | — |

唯一约束：`name`。

### `datasets`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `name` | VARCHAR(120) | — | 否 | — |
| `description` | TEXT | — | 否 | — |
| `uploader_id` | INTEGER | FK | 否 | — |
| `created` | VARCHAR(40) | — | 否 | — |

外键：`uploader_id` → `users.id`，删除策略 `NO ACTION`。

### `detections`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `frame_id` | INTEGER | FK | 否 | — |
| `label` | VARCHAR(30) | — | 否 | — |
| `confidence` | FLOAT | — | 否 | — |
| `xyxy` | JSON | — | 否 | — |

外键：`frame_id` → `frames.id`，删除策略 `NO ACTION`。

### `frames`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `job_id` | INTEGER | FK | 否 | — |
| `stage` | VARCHAR(40) | — | 否 | — |
| `frame_index` | INTEGER | — | 否 | — |
| `file_id` | INTEGER | FK | 否 | — |
| `width` | INTEGER | — | 否 | — |
| `height` | INTEGER | — | 否 | — |
| `inference_ms` | FLOAT | — | 否 | — |
| `end_to_end_ms` | FLOAT | — | 否 | — |

唯一约束：`job_id, stage, frame_index`。

外键：`file_id` → `assets.id`，删除策略 `NO ACTION`。

外键：`job_id` → `jobs.id`，删除策略 `NO ACTION`。

### `images`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `dataset_id` | INTEGER | FK | 否 | — |
| `asset_id` | INTEGER | FK | 否 | — |
| `uploader_id` | INTEGER | FK | 否 | — |
| `filename` | VARCHAR(160) | — | 否 | — |
| `split` | VARCHAR(20) | — | 否 | — |
| `width` | INTEGER | — | 否 | — |
| `height` | INTEGER | — | 否 | — |
| `revision` | INTEGER | — | 否 | — |
| `claim_user` | INTEGER | FK | 是 | — |
| `claim_expires` | INTEGER | — | 否 | — |

唯一约束：`dataset_id, asset_id`。

外键：`claim_user` → `users.id`，删除策略 `NO ACTION`。

外键：`uploader_id` → `users.id`，删除策略 `NO ACTION`。

外键：`asset_id` → `assets.id`，删除策略 `NO ACTION`。

外键：`dataset_id` → `datasets.id`，删除策略 `NO ACTION`。

### `job_events`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `job_id` | INTEGER | FK | 否 | — |
| `kind` | VARCHAR(50) | — | 否 | — |
| `payload` | JSON | — | 否 | — |
| `created` | VARCHAR(40) | — | 否 | — |

外键：`job_id` → `jobs.id`，删除策略 `NO ACTION`。

### `jobs`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `kind` | VARCHAR(30) | — | 否 | — |
| `owner_id` | INTEGER | FK | 否 | — |
| `model_id` | INTEGER | FK | 否 | — |
| `dataset_id` | INTEGER | FK | 是 | — |
| `parameters` | JSON | — | 否 | — |
| `snapshot` | JSON | — | 否 | — |
| `status` | VARCHAR(20) | — | 否 | — |
| `stop_requested` | BOOLEAN | — | 否 | — |
| `created` | VARCHAR(40) | — | 否 | — |
| `started` | VARCHAR(40) | — | 是 | — |
| `finished` | VARCHAR(40) | — | 是 | — |
| `exit_code` | INTEGER | — | 是 | — |
| `error` | TEXT | — | 否 | — |
| `summary` | JSON | — | 否 | — |

外键：`dataset_id` → `datasets.id`，删除策略 `NO ACTION`。

外键：`model_id` → `models.id`，删除策略 `NO ACTION`。

外键：`owner_id` → `users.id`，删除策略 `NO ACTION`。

### `login_sessions`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `digest` | VARCHAR(64) | PK,UK | 否 | — |
| `user_id` | INTEGER | FK | 否 | — |
| `expires` | INTEGER | — | 否 | — |

唯一约束：`digest`。

外键：`user_id` → `users.id`，删除策略 `NO ACTION`。

### `metrics`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `job_id` | INTEGER | FK | 否 | — |
| `stage` | VARCHAR(30) | — | 否 | — |
| `epoch` | INTEGER | — | 否 | — |
| `batch` | INTEGER | — | 否 | — |
| `values` | JSON | — | 否 | — |

唯一约束：`job_id, stage, epoch, batch`。

外键：`job_id` → `jobs.id`，删除策略 `NO ACTION`。

### `models`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `name` | VARCHAR(160) | — | 否 | — |
| `asset_id` | INTEGER | FK | 否 | — |
| `format` | VARCHAR(10) | — | 否 | — |
| `int8` | BOOLEAN | — | 否 | — |
| `parent_id` | INTEGER | FK | 是 | — |
| `job_id` | INTEGER | FK | 是 | — |
| `uploader_id` | INTEGER | FK | 否 | — |
| `created` | VARCHAR(40) | — | 否 | — |

外键：`uploader_id` → `users.id`，删除策略 `NO ACTION`。

外键：`job_id` → `jobs.id`，删除策略 `NO ACTION`。

外键：`parent_id` → `models.id`，删除策略 `NO ACTION`。

外键：`asset_id` → `assets.id`，删除策略 `NO ACTION`。

### `quantization_reports`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `job_id` | INTEGER | FK,UK | 否 | — |
| `report` | JSON | — | 否 | — |

唯一约束：`job_id`。

外键：`job_id` → `jobs.id`，删除策略 `NO ACTION`。

### `schema_version`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |

### `users`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `username` | VARCHAR(80) | UK | 否 | — |
| `password_hash` | TEXT | — | 否 | — |
| `role` | VARCHAR(20) | — | 否 | — |
| `enabled` | BOOLEAN | — | 否 | — |
| `created` | VARCHAR(40) | — | 否 | — |

唯一约束：`username`。
