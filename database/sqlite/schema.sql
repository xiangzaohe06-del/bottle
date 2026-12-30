-- Bottle Lab local SQLite schema, version 2. UTF-8.
-- Shared by the Qt resource and standalone SQLite initialization.
-- Idempotent, non-destructive upgrade from version 1.
PRAGMA foreign_keys=ON;
BEGIN IMMEDIATE;

CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY,name TEXT NOT NULL UNIQUE CHECK(length(trim(name)) BETWEEN 1 AND 80),created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);
CREATE TABLE IF NOT EXISTS datasets(id INTEGER PRIMARY KEY,name TEXT NOT NULL,source_root TEXT NOT NULL UNIQUE,uploader_id INTEGER NOT NULL REFERENCES users(id),description TEXT NOT NULL DEFAULT '',created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);
CREATE TABLE IF NOT EXISTS categories(id INTEGER PRIMARY KEY,yolo_id INTEGER NOT NULL UNIQUE,name TEXT NOT NULL UNIQUE);
CREATE TABLE IF NOT EXISTS dataset_versions(id INTEGER PRIMARY KEY,dataset_id INTEGER NOT NULL REFERENCES datasets(id),fingerprint TEXT NOT NULL,created_by INTEGER NOT NULL REFERENCES users(id),submitted_by INTEGER REFERENCES users(id),manifest_json TEXT NOT NULL,created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,UNIQUE(dataset_id,fingerprint));
CREATE TABLE IF NOT EXISTS dataset_images(id INTEGER PRIMARY KEY,version_id INTEGER NOT NULL REFERENCES dataset_versions(id),split TEXT NOT NULL,original_path TEXT NOT NULL,asset_path TEXT NOT NULL,sha256 TEXT NOT NULL,width INTEGER NOT NULL,height INTEGER NOT NULL,label_present INTEGER NOT NULL,label_sha256 TEXT NOT NULL,labelme_json TEXT,UNIQUE(version_id,original_path));
CREATE TABLE IF NOT EXISTS annotations(id INTEGER PRIMARY KEY,image_id INTEGER NOT NULL REFERENCES dataset_images(id),category_id INTEGER NOT NULL REFERENCES categories(id),shape TEXT NOT NULL DEFAULT 'rectangle',x REAL NOT NULL,y REAL NOT NULL,width REAL NOT NULL,height REAL NOT NULL);
CREATE TABLE IF NOT EXISTS tasks(id INTEGER PRIMARY KEY,kind TEXT NOT NULL CHECK(kind IN ('training','inference','quantization','int8_inference')),actor_id INTEGER NOT NULL REFERENCES users(id),version_id INTEGER REFERENCES dataset_versions(id),input_model_id INTEGER REFERENCES models(id),output_model_id INTEGER REFERENCES models(id),parameters_json TEXT NOT NULL,output_path TEXT NOT NULL,status TEXT NOT NULL CHECK(status IN ('running','completed','failed','stopped','interrupted')),started_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,finished_at TEXT,exit_code INTEGER,error TEXT NOT NULL DEFAULT '',summary_json TEXT NOT NULL DEFAULT '{}');
CREATE TABLE IF NOT EXISTS models(id INTEGER PRIMARY KEY,path TEXT NOT NULL,sha256 TEXT NOT NULL UNIQUE,format TEXT NOT NULL,bytes INTEGER NOT NULL,task_id INTEGER REFERENCES tasks(id),parent_id INTEGER REFERENCES models(id),created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);
CREATE TABLE IF NOT EXISTS training_metrics(id INTEGER PRIMARY KEY,task_id INTEGER NOT NULL REFERENCES tasks(id),stage TEXT NOT NULL,epoch INTEGER NOT NULL,batch INTEGER NOT NULL DEFAULT 0,values_json TEXT NOT NULL,UNIQUE(task_id,stage,epoch,batch));
CREATE TABLE IF NOT EXISTS inference_frames(id INTEGER PRIMARY KEY,task_id INTEGER NOT NULL REFERENCES tasks(id),stage TEXT NOT NULL,frame_index INTEGER NOT NULL,source TEXT NOT NULL,image_path TEXT NOT NULL,width INTEGER NOT NULL,height INTEGER NOT NULL,inference_ms REAL NOT NULL,end_to_end_ms REAL NOT NULL,UNIQUE(task_id,stage,frame_index));
CREATE TABLE IF NOT EXISTS detections(id INTEGER PRIMARY KEY,frame_id INTEGER NOT NULL REFERENCES inference_frames(id) ON DELETE CASCADE,class_id INTEGER NOT NULL,label TEXT NOT NULL,confidence REAL NOT NULL CHECK(confidence BETWEEN 0 AND 1),x1 REAL NOT NULL,y1 REAL NOT NULL,x2 REAL NOT NULL,y2 REAL NOT NULL);
CREATE TABLE IF NOT EXISTS quantization_reports(id INTEGER PRIMARY KEY,task_id INTEGER NOT NULL UNIQUE REFERENCES tasks(id),report_json TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS task_events(id INTEGER PRIMARY KEY,task_id INTEGER NOT NULL REFERENCES tasks(id),event TEXT NOT NULL,payload_json TEXT NOT NULL,created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);
CREATE TABLE IF NOT EXISTS audit_logs(id INTEGER PRIMARY KEY,actor_id INTEGER REFERENCES users(id),action TEXT NOT NULL,entity_id INTEGER,details TEXT NOT NULL DEFAULT '',created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);
CREATE INDEX IF NOT EXISTS idx_tasks_time ON tasks(started_at);
CREATE INDEX IF NOT EXISTS idx_frames_task ON inference_frames(task_id);
CREATE INDEX IF NOT EXISTS idx_detections_frame ON detections(frame_id);

CREATE TABLE IF NOT EXISTS roles(id INTEGER PRIMARY KEY,code TEXT NOT NULL UNIQUE,name TEXT NOT NULL,description TEXT NOT NULL DEFAULT '');
CREATE TABLE IF NOT EXISTS menus(id INTEGER PRIMARY KEY,code TEXT NOT NULL UNIQUE,name TEXT NOT NULL,scope TEXT NOT NULL CHECK(scope IN ('local','remote','system')),page_index INTEGER NOT NULL CHECK(page_index>=0),sort_order INTEGER NOT NULL DEFAULT 0,UNIQUE(scope,page_index));
CREATE TABLE IF NOT EXISTS user_roles(id INTEGER PRIMARY KEY,user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,role_id INTEGER NOT NULL REFERENCES roles(id) ON DELETE CASCADE,UNIQUE(user_id,role_id));
CREATE TABLE IF NOT EXISTS role_menus(id INTEGER PRIMARY KEY,role_id INTEGER NOT NULL REFERENCES roles(id) ON DELETE CASCADE,menu_id INTEGER NOT NULL REFERENCES menus(id) ON DELETE CASCADE,UNIQUE(role_id,menu_id));
CREATE INDEX IF NOT EXISTS idx_user_roles_role ON user_roles(role_id);
CREATE INDEX IF NOT EXISTS idx_role_menus_menu ON role_menus(menu_id);

-- Local operator identity only. No local password or remote login is created.
INSERT OR IGNORE INTO users(name) VALUES('admin');
INSERT OR IGNORE INTO roles(code,name,description) VALUES('admin','管理员','查看全部功能与系统基础数据');
INSERT OR IGNORE INTO roles(code,name,description) VALUES('member','实验成员','使用标注、训练、推理、量化与数据档案');
INSERT OR IGNORE INTO categories(yolo_id,name) VALUES(0,'bottle');
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('annotation','图像标注','local',0,10);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('training','模型训练','local',1,20);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('inference','模型推理','local',2,30);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('quantization','模型量化','local',3,40);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('int8_inference','INT8 推理','local',4,50);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('history','数据档案','local',5,60);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('remote_data','数据与模型','remote',0,70);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('remote_jobs','远程计算','remote',1,80);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('remote_annotation','协作标注','remote',2,90);
INSERT OR IGNORE INTO menus(code,name,scope,page_index,sort_order) VALUES('system_data','系统基础数据','system',0,100);
INSERT OR IGNORE INTO user_roles(user_id,role_id) SELECT u.id,r.id FROM users u JOIN roles r ON r.code='admin' WHERE u.name='admin';
INSERT OR IGNORE INTO user_roles(user_id,role_id) SELECT u.id,r.id FROM users u JOIN roles r ON r.code='member' WHERE u.name<>'admin' AND NOT EXISTS(SELECT 1 FROM user_roles ur WHERE ur.user_id=u.id);
INSERT OR IGNORE INTO role_menus(role_id,menu_id) SELECT r.id,m.id FROM roles r CROSS JOIN menus m WHERE r.code='admin' OR (r.code='member' AND m.scope IN ('local','remote'));
PRAGMA user_version=2;
COMMIT;
