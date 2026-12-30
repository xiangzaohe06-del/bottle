# 单机 SQLite 完整 ER 图与数据字典

由 `scripts/export_database_docs.py` 根据实际结构生成，共 18 张表、23 条外键关系。

建表来源：`database/sqlite/schema.sql`。PK 为主键，FK 为外键，UK 为单列唯一键；复合唯一约束在数据字典中列出。关系表示数据库约束，业务上传来源等非外键引用不会伪画成外键。

```mermaid
erDiagram
    annotations {
        INTEGER id PK
        INTEGER image_id FK
        INTEGER category_id FK
        TEXT shape
        REAL x
        REAL y
        REAL width
        REAL height
    }
    audit_logs {
        INTEGER id PK
        INTEGER actor_id FK
        TEXT action
        INTEGER entity_id
        TEXT details
        TEXT created_at
    }
    categories {
        INTEGER id PK
        INTEGER yolo_id UK
        TEXT name UK
    }
    dataset_images {
        INTEGER id PK
        INTEGER version_id FK
        TEXT split
        TEXT original_path
        TEXT asset_path
        TEXT sha256
        INTEGER width
        INTEGER height
        INTEGER label_present
        TEXT label_sha256
        TEXT labelme_json
    }
    dataset_versions {
        INTEGER id PK
        INTEGER dataset_id FK
        TEXT fingerprint
        INTEGER created_by FK
        INTEGER submitted_by FK
        TEXT manifest_json
        TEXT created_at
    }
    datasets {
        INTEGER id PK
        TEXT name
        TEXT source_root UK
        INTEGER uploader_id FK
        TEXT description
        TEXT created_at
    }
    detections {
        INTEGER id PK
        INTEGER frame_id FK
        INTEGER class_id
        TEXT label
        REAL confidence
        REAL x1
        REAL y1
        REAL x2
        REAL y2
    }
    inference_frames {
        INTEGER id PK
        INTEGER task_id FK
        TEXT stage
        INTEGER frame_index
        TEXT source
        TEXT image_path
        INTEGER width
        INTEGER height
        REAL inference_ms
        REAL end_to_end_ms
    }
    menus {
        INTEGER id PK
        TEXT code UK
        TEXT name
        TEXT scope
        INTEGER page_index
        INTEGER sort_order
    }
    models {
        INTEGER id PK
        TEXT path
        TEXT sha256 UK
        TEXT format
        INTEGER bytes
        INTEGER task_id FK
        INTEGER parent_id FK
        TEXT created_at
    }
    quantization_reports {
        INTEGER id PK
        INTEGER task_id FK,UK
        TEXT report_json
    }
    role_menus {
        INTEGER id PK
        INTEGER role_id FK
        INTEGER menu_id FK
    }
    roles {
        INTEGER id PK
        TEXT code UK
        TEXT name
        TEXT description
    }
    task_events {
        INTEGER id PK
        INTEGER task_id FK
        TEXT event
        TEXT payload_json
        TEXT created_at
    }
    tasks {
        INTEGER id PK
        TEXT kind
        INTEGER actor_id FK
        INTEGER version_id FK
        INTEGER input_model_id FK
        INTEGER output_model_id FK
        TEXT parameters_json
        TEXT output_path
        TEXT status
        TEXT started_at
        TEXT finished_at
        INTEGER exit_code
        TEXT error
        TEXT summary_json
    }
    training_metrics {
        INTEGER id PK
        INTEGER task_id FK
        TEXT stage
        INTEGER epoch
        INTEGER batch
        TEXT values_json
    }
    user_roles {
        INTEGER id PK
        INTEGER user_id FK
        INTEGER role_id FK
    }
    users {
        INTEGER id PK
        TEXT name UK
        TEXT created_at
    }
    categories ||..o{ annotations : "category_id"
    dataset_images ||..o{ annotations : "image_id"
    users |o..o{ audit_logs : "actor_id"
    dataset_versions ||..o{ dataset_images : "version_id"
    users |o..o{ dataset_versions : "submitted_by"
    users ||..o{ dataset_versions : "created_by"
    datasets ||..o{ dataset_versions : "dataset_id"
    users ||..o{ datasets : "uploader_id"
    inference_frames ||..o{ detections : "frame_id"
    tasks ||..o{ inference_frames : "task_id"
    models |o..o{ models : "parent_id"
    tasks |o..o{ models : "task_id"
    tasks ||..o| quantization_reports : "task_id"
    menus ||..o{ role_menus : "menu_id"
    roles ||..o{ role_menus : "role_id"
    tasks ||..o{ task_events : "task_id"
    models |o..o{ tasks : "output_model_id"
    models |o..o{ tasks : "input_model_id"
    dataset_versions |o..o{ tasks : "version_id"
    users ||..o{ tasks : "actor_id"
    tasks ||..o{ training_metrics : "task_id"
    roles ||..o{ user_roles : "role_id"
    users ||..o{ user_roles : "user_id"
```

## 完整字段与约束

### `annotations`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `image_id` | INTEGER | FK | 否 | — |
| `category_id` | INTEGER | FK | 否 | — |
| `shape` | TEXT | — | 否 | 'rectangle' |
| `x` | REAL | — | 否 | — |
| `y` | REAL | — | 否 | — |
| `width` | REAL | — | 否 | — |
| `height` | REAL | — | 否 | — |

外键：`category_id` → `categories.id`，删除策略 `NO ACTION`。

外键：`image_id` → `dataset_images.id`，删除策略 `NO ACTION`。

### `audit_logs`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `actor_id` | INTEGER | FK | 是 | — |
| `action` | TEXT | — | 否 | — |
| `entity_id` | INTEGER | — | 是 | — |
| `details` | TEXT | — | 否 | '' |
| `created_at` | TEXT | — | 否 | CURRENT_TIMESTAMP |

外键：`actor_id` → `users.id`，删除策略 `NO ACTION`。

### `categories`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `yolo_id` | INTEGER | UK | 否 | — |
| `name` | TEXT | UK | 否 | — |

唯一约束：`name`。

唯一约束：`yolo_id`。

### `dataset_images`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `version_id` | INTEGER | FK | 否 | — |
| `split` | TEXT | — | 否 | — |
| `original_path` | TEXT | — | 否 | — |
| `asset_path` | TEXT | — | 否 | — |
| `sha256` | TEXT | — | 否 | — |
| `width` | INTEGER | — | 否 | — |
| `height` | INTEGER | — | 否 | — |
| `label_present` | INTEGER | — | 否 | — |
| `label_sha256` | TEXT | — | 否 | — |
| `labelme_json` | TEXT | — | 是 | — |

唯一约束：`version_id, original_path`。

外键：`version_id` → `dataset_versions.id`，删除策略 `NO ACTION`。

### `dataset_versions`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `dataset_id` | INTEGER | FK | 否 | — |
| `fingerprint` | TEXT | — | 否 | — |
| `created_by` | INTEGER | FK | 否 | — |
| `submitted_by` | INTEGER | FK | 是 | — |
| `manifest_json` | TEXT | — | 否 | — |
| `created_at` | TEXT | — | 否 | CURRENT_TIMESTAMP |

唯一约束：`dataset_id, fingerprint`。

外键：`submitted_by` → `users.id`，删除策略 `NO ACTION`。

外键：`created_by` → `users.id`，删除策略 `NO ACTION`。

外键：`dataset_id` → `datasets.id`，删除策略 `NO ACTION`。

### `datasets`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `name` | TEXT | — | 否 | — |
| `source_root` | TEXT | UK | 否 | — |
| `uploader_id` | INTEGER | FK | 否 | — |
| `description` | TEXT | — | 否 | '' |
| `created_at` | TEXT | — | 否 | CURRENT_TIMESTAMP |

唯一约束：`source_root`。

外键：`uploader_id` → `users.id`，删除策略 `NO ACTION`。

### `detections`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `frame_id` | INTEGER | FK | 否 | — |
| `class_id` | INTEGER | — | 否 | — |
| `label` | TEXT | — | 否 | — |
| `confidence` | REAL | — | 否 | — |
| `x1` | REAL | — | 否 | — |
| `y1` | REAL | — | 否 | — |
| `x2` | REAL | — | 否 | — |
| `y2` | REAL | — | 否 | — |

外键：`frame_id` → `inference_frames.id`，删除策略 `CASCADE`。

### `inference_frames`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `task_id` | INTEGER | FK | 否 | — |
| `stage` | TEXT | — | 否 | — |
| `frame_index` | INTEGER | — | 否 | — |
| `source` | TEXT | — | 否 | — |
| `image_path` | TEXT | — | 否 | — |
| `width` | INTEGER | — | 否 | — |
| `height` | INTEGER | — | 否 | — |
| `inference_ms` | REAL | — | 否 | — |
| `end_to_end_ms` | REAL | — | 否 | — |

唯一约束：`task_id, stage, frame_index`。

外键：`task_id` → `tasks.id`，删除策略 `NO ACTION`。

### `menus`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `code` | TEXT | UK | 否 | — |
| `name` | TEXT | — | 否 | — |
| `scope` | TEXT | — | 否 | — |
| `page_index` | INTEGER | — | 否 | — |
| `sort_order` | INTEGER | — | 否 | 0 |

唯一约束：`scope, page_index`。

唯一约束：`code`。

### `models`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `path` | TEXT | — | 否 | — |
| `sha256` | TEXT | UK | 否 | — |
| `format` | TEXT | — | 否 | — |
| `bytes` | INTEGER | — | 否 | — |
| `task_id` | INTEGER | FK | 是 | — |
| `parent_id` | INTEGER | FK | 是 | — |
| `created_at` | TEXT | — | 否 | CURRENT_TIMESTAMP |

唯一约束：`sha256`。

外键：`parent_id` → `models.id`，删除策略 `NO ACTION`。

外键：`task_id` → `tasks.id`，删除策略 `NO ACTION`。

### `quantization_reports`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `task_id` | INTEGER | FK,UK | 否 | — |
| `report_json` | TEXT | — | 否 | — |

唯一约束：`task_id`。

外键：`task_id` → `tasks.id`，删除策略 `NO ACTION`。

### `role_menus`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `role_id` | INTEGER | FK | 否 | — |
| `menu_id` | INTEGER | FK | 否 | — |

唯一约束：`role_id, menu_id`。

外键：`menu_id` → `menus.id`，删除策略 `CASCADE`。

外键：`role_id` → `roles.id`，删除策略 `CASCADE`。

### `roles`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `code` | TEXT | UK | 否 | — |
| `name` | TEXT | — | 否 | — |
| `description` | TEXT | — | 否 | '' |

唯一约束：`code`。

### `task_events`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `task_id` | INTEGER | FK | 否 | — |
| `event` | TEXT | — | 否 | — |
| `payload_json` | TEXT | — | 否 | — |
| `created_at` | TEXT | — | 否 | CURRENT_TIMESTAMP |

外键：`task_id` → `tasks.id`，删除策略 `NO ACTION`。

### `tasks`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `kind` | TEXT | — | 否 | — |
| `actor_id` | INTEGER | FK | 否 | — |
| `version_id` | INTEGER | FK | 是 | — |
| `input_model_id` | INTEGER | FK | 是 | — |
| `output_model_id` | INTEGER | FK | 是 | — |
| `parameters_json` | TEXT | — | 否 | — |
| `output_path` | TEXT | — | 否 | — |
| `status` | TEXT | — | 否 | — |
| `started_at` | TEXT | — | 否 | CURRENT_TIMESTAMP |
| `finished_at` | TEXT | — | 是 | — |
| `exit_code` | INTEGER | — | 是 | — |
| `error` | TEXT | — | 否 | '' |
| `summary_json` | TEXT | — | 否 | '{}' |

外键：`output_model_id` → `models.id`，删除策略 `NO ACTION`。

外键：`input_model_id` → `models.id`，删除策略 `NO ACTION`。

外键：`version_id` → `dataset_versions.id`，删除策略 `NO ACTION`。

外键：`actor_id` → `users.id`，删除策略 `NO ACTION`。

### `training_metrics`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `task_id` | INTEGER | FK | 否 | — |
| `stage` | TEXT | — | 否 | — |
| `epoch` | INTEGER | — | 否 | — |
| `batch` | INTEGER | — | 否 | 0 |
| `values_json` | TEXT | — | 否 | — |

唯一约束：`task_id, stage, epoch, batch`。

外键：`task_id` → `tasks.id`，删除策略 `NO ACTION`。

### `user_roles`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `user_id` | INTEGER | FK | 否 | — |
| `role_id` | INTEGER | FK | 否 | — |

唯一约束：`user_id, role_id`。

外键：`role_id` → `roles.id`，删除策略 `CASCADE`。

外键：`user_id` → `users.id`，删除策略 `CASCADE`。

### `users`

| 字段 | 类型 | 键 | 可空 | 默认值 |
|---|---|---|---|---|
| `id` | INTEGER | PK | 否 | — |
| `name` | TEXT | UK | 否 | — |
| `created_at` | TEXT | — | 否 | CURRENT_TIMESTAMP |

唯一约束：`name`。
