-- Generated from server/db.py; initialize an EMPTY server database only.
-- Python ORM defaults are supplied by the service, not SQL DEFAULT clauses.
-- Create the authenticated administrator with: python -m server.admin --username admin --role admin
BEGIN;

CREATE TABLE categories (
	id INTEGER NOT NULL, 
	name VARCHAR(80) NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (name)
);

CREATE TABLE schema_version (
	id SERIAL NOT NULL, 
	PRIMARY KEY (id)
);

CREATE TABLE users (
	id SERIAL NOT NULL, 
	username VARCHAR(80) NOT NULL, 
	password_hash TEXT NOT NULL, 
	role VARCHAR(20) NOT NULL, 
	enabled BOOLEAN NOT NULL, 
	created VARCHAR(40) NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (username)
);

CREATE TABLE assets (
	id SERIAL NOT NULL, 
	sha256 VARCHAR(64) NOT NULL, 
	path TEXT NOT NULL, 
	media_type VARCHAR(100) NOT NULL, 
	size INTEGER NOT NULL, 
	uploader_id INTEGER NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (sha256), 
	FOREIGN KEY(uploader_id) REFERENCES users (id)
);

CREATE TABLE audit (
	id SERIAL NOT NULL, 
	actor_id INTEGER NOT NULL, 
	action VARCHAR(50) NOT NULL, 
	entity_id INTEGER NOT NULL, 
	created VARCHAR(40) NOT NULL, 
	PRIMARY KEY (id), 
	FOREIGN KEY(actor_id) REFERENCES users (id)
);

CREATE TABLE datasets (
	id SERIAL NOT NULL, 
	name VARCHAR(120) NOT NULL, 
	description TEXT NOT NULL, 
	uploader_id INTEGER NOT NULL, 
	created VARCHAR(40) NOT NULL, 
	PRIMARY KEY (id), 
	FOREIGN KEY(uploader_id) REFERENCES users (id)
);

CREATE TABLE login_sessions (
	digest VARCHAR(64) NOT NULL, 
	user_id INTEGER NOT NULL, 
	expires INTEGER NOT NULL, 
	PRIMARY KEY (digest), 
	FOREIGN KEY(user_id) REFERENCES users (id)
);

CREATE TABLE images (
	id SERIAL NOT NULL, 
	dataset_id INTEGER NOT NULL, 
	asset_id INTEGER NOT NULL, 
	uploader_id INTEGER NOT NULL, 
	filename VARCHAR(160) NOT NULL, 
	split VARCHAR(20) NOT NULL, 
	width INTEGER NOT NULL, 
	height INTEGER NOT NULL, 
	revision INTEGER NOT NULL, 
	claim_user INTEGER, 
	claim_expires INTEGER NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (dataset_id, asset_id), 
	FOREIGN KEY(dataset_id) REFERENCES datasets (id), 
	FOREIGN KEY(asset_id) REFERENCES assets (id), 
	FOREIGN KEY(uploader_id) REFERENCES users (id), 
	FOREIGN KEY(claim_user) REFERENCES users (id)
);

CREATE TABLE jobs (
	id SERIAL NOT NULL, 
	kind VARCHAR(30) NOT NULL, 
	owner_id INTEGER NOT NULL, 
	model_id INTEGER NOT NULL, 
	dataset_id INTEGER, 
	parameters JSON NOT NULL, 
	snapshot JSON NOT NULL, 
	status VARCHAR(20) NOT NULL, 
	stop_requested BOOLEAN NOT NULL, 
	created VARCHAR(40) NOT NULL, 
	started VARCHAR(40), 
	finished VARCHAR(40), 
	exit_code INTEGER, 
	error TEXT NOT NULL, 
	summary JSON NOT NULL, 
	PRIMARY KEY (id), 
	FOREIGN KEY(owner_id) REFERENCES users (id), 
	FOREIGN KEY(dataset_id) REFERENCES datasets (id)
);

CREATE TABLE models (
	id SERIAL NOT NULL, 
	name VARCHAR(160) NOT NULL, 
	asset_id INTEGER NOT NULL, 
	format VARCHAR(10) NOT NULL, 
	int8 BOOLEAN NOT NULL, 
	parent_id INTEGER, 
	job_id INTEGER, 
	uploader_id INTEGER NOT NULL, 
	created VARCHAR(40) NOT NULL, 
	PRIMARY KEY (id), 
	FOREIGN KEY(asset_id) REFERENCES assets (id), 
	FOREIGN KEY(parent_id) REFERENCES models (id), 
	FOREIGN KEY(uploader_id) REFERENCES users (id)
);

CREATE TABLE annotations (
	id SERIAL NOT NULL, 
	image_id INTEGER NOT NULL, 
	revision INTEGER NOT NULL, 
	annotator_id INTEGER NOT NULL, 
	labelme JSON NOT NULL, 
	boxes JSON NOT NULL, 
	created VARCHAR(40) NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (image_id, revision), 
	FOREIGN KEY(image_id) REFERENCES images (id), 
	FOREIGN KEY(annotator_id) REFERENCES users (id)
);

CREATE TABLE frames (
	id SERIAL NOT NULL, 
	job_id INTEGER NOT NULL, 
	stage VARCHAR(40) NOT NULL, 
	frame_index INTEGER NOT NULL, 
	file_id INTEGER NOT NULL, 
	width INTEGER NOT NULL, 
	height INTEGER NOT NULL, 
	inference_ms FLOAT NOT NULL, 
	end_to_end_ms FLOAT NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (job_id, stage, frame_index), 
	FOREIGN KEY(job_id) REFERENCES jobs (id), 
	FOREIGN KEY(file_id) REFERENCES assets (id)
);

CREATE TABLE job_events (
	id SERIAL NOT NULL, 
	job_id INTEGER NOT NULL, 
	kind VARCHAR(50) NOT NULL, 
	payload JSON NOT NULL, 
	created VARCHAR(40) NOT NULL, 
	PRIMARY KEY (id), 
	FOREIGN KEY(job_id) REFERENCES jobs (id)
);

CREATE TABLE metrics (
	id SERIAL NOT NULL, 
	job_id INTEGER NOT NULL, 
	stage VARCHAR(30) NOT NULL, 
	epoch INTEGER NOT NULL, 
	batch INTEGER NOT NULL, 
	values JSON NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (job_id, stage, epoch, batch), 
	FOREIGN KEY(job_id) REFERENCES jobs (id)
);

CREATE TABLE quantization_reports (
	id SERIAL NOT NULL, 
	job_id INTEGER NOT NULL, 
	report JSON NOT NULL, 
	PRIMARY KEY (id), 
	UNIQUE (job_id), 
	FOREIGN KEY(job_id) REFERENCES jobs (id)
);

CREATE TABLE detections (
	id SERIAL NOT NULL, 
	frame_id INTEGER NOT NULL, 
	label VARCHAR(30) NOT NULL, 
	confidence FLOAT NOT NULL, 
	xyxy JSON NOT NULL, 
	PRIMARY KEY (id), 
	FOREIGN KEY(frame_id) REFERENCES frames (id)
);

CREATE INDEX ix_jobs_status ON jobs (status);

CREATE INDEX ix_job_events_job_id ON job_events (job_id);

CREATE INDEX ix_detections_frame_id ON detections (frame_id);

ALTER TABLE jobs ADD CONSTRAINT fk_jobs_model FOREIGN KEY(model_id) REFERENCES models (id);

ALTER TABLE models ADD CONSTRAINT fk_models_job FOREIGN KEY(job_id) REFERENCES jobs (id);

INSERT INTO schema_version(id) VALUES(1);

INSERT INTO categories(id,name) VALUES(0,'bottle');

COMMIT;
