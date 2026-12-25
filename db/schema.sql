PRAGMA foreign_keys = ON;

BEGIN;

CREATE TABLE IF NOT EXISTS categories (
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE CHECK (length(trim(name)) > 0 AND length(name) <= 30)
);

INSERT OR IGNORE INTO categories (id, name) VALUES (1, '未分类');

CREATE TABLE IF NOT EXISTS books (
    id INTEGER PRIMARY KEY,
    code TEXT NOT NULL UNIQUE CHECK (length(trim(code)) > 0),
    title TEXT NOT NULL CHECK (length(trim(title)) > 0),
    author TEXT NOT NULL CHECK (length(trim(author)) > 0),
    category_id INTEGER NOT NULL DEFAULT 1 REFERENCES categories (id) ON DELETE RESTRICT,
    isbn TEXT NOT NULL DEFAULT '' CHECK (length(isbn) <= 32),
    publisher TEXT NOT NULL DEFAULT '' CHECK (length(publisher) <= 100),
    publish_year INTEGER CHECK (
        publish_year IS NULL OR (
            typeof(publish_year) = 'integer' AND publish_year BETWEEN 1000 AND 2100
        )
    ),
    location TEXT NOT NULL DEFAULT '' CHECK (length(location) <= 64),
    total_count INTEGER NOT NULL CHECK (typeof(total_count) = 'integer' AND total_count >= 0),
    available_count INTEGER NOT NULL CHECK (
        typeof(available_count) = 'integer' AND available_count BETWEEN 0 AND total_count
    ),
    is_active INTEGER NOT NULL DEFAULT 1 CHECK (is_active IN (0, 1))
);

CREATE TABLE IF NOT EXISTS users (
    id INTEGER PRIMARY KEY,
    username TEXT NOT NULL UNIQUE CHECK (length(trim(username)) > 0),
    display_name TEXT NOT NULL CHECK (length(trim(display_name)) > 0),
    password_hash TEXT NOT NULL CHECK (length(trim(password_hash)) > 0),
    role TEXT NOT NULL CHECK (role IN ('admin', 'reader')),
    is_active INTEGER NOT NULL DEFAULT 1 CHECK (is_active IN (0, 1)),
    reader_card_no TEXT NOT NULL DEFAULT '' CHECK (length(reader_card_no) <= 32),
    department TEXT NOT NULL DEFAULT '' CHECK (length(department) <= 50),
    contact TEXT NOT NULL DEFAULT '' CHECK (length(contact) <= 64),
    reader_type TEXT NOT NULL DEFAULT '普通读者' CHECK (length(reader_type) <= 20)
);

CREATE TABLE IF NOT EXISTS loans (
    id INTEGER PRIMARY KEY,
    book_id INTEGER NOT NULL REFERENCES books (id) ON DELETE RESTRICT,
    reader_id INTEGER NOT NULL REFERENCES users (id) ON DELETE RESTRICT,
    borrowed_at TEXT NOT NULL CHECK (
        strftime('%Y-%m-%dT%H:%M:%SZ', borrowed_at, '+0 seconds') IS borrowed_at
    ),
    due_at TEXT CHECK (
        due_at IS NULL OR strftime('%Y-%m-%dT%H:%M:%SZ', due_at, '+0 seconds') IS due_at
    ),
    returned_at TEXT CHECK (
        returned_at IS NULL OR (
            strftime('%Y-%m-%dT%H:%M:%SZ', returned_at, '+0 seconds') IS returned_at
            AND returned_at >= borrowed_at
        )
    ),
    -- 管理员代办审计字段：仅管理员代借代还时写入，读者自助借还保持 NULL。
    operator_id INTEGER REFERENCES users (id) ON DELETE RESTRICT,
    return_operator_id INTEGER REFERENCES users (id) ON DELETE RESTRICT,
    -- 经办人：每次借还都记录，读者自助时即本人；管理员代办时为管理员账号。
    borrowed_by INTEGER REFERENCES users (id) ON DELETE SET NULL,
    returned_by INTEGER REFERENCES users (id) ON DELETE SET NULL
);

CREATE UNIQUE INDEX IF NOT EXISTS loans_one_open_per_reader_book
    ON loans (reader_id, book_id) WHERE returned_at IS NULL;

CREATE TRIGGER IF NOT EXISTS readers_keep_active_while_borrowing
BEFORE UPDATE OF is_active ON users
WHEN OLD.role = 'reader' AND OLD.is_active = 1 AND NEW.is_active = 0
     AND EXISTS (SELECT 1 FROM loans WHERE reader_id = OLD.id AND returned_at IS NULL)
BEGIN
    SELECT RAISE(ABORT, 'reader_has_active_loans');
END;

COMMIT;
