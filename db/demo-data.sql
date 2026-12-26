-- 在已建表的空白演示库运行一次。四个账号仅用于课程演示，密码由初始化代码
-- 设为与用户名（学号）相同的高强度加盐哈希；请勿复用到其他系统。
PRAGMA foreign_keys = ON;

BEGIN IMMEDIATE;

INSERT OR IGNORE INTO categories (id, name) VALUES
    (2, '武侠'),
    (3, '世界名著'),
    (4, '科幻文学'),
    (5, '文学'),
    (6, '历史');

INSERT OR ROLLBACK INTO users
    (id, username, display_name, password_hash, role, is_active,
     reader_card_no, department, contact, reader_type) VALUES
    (1, '25334162', '张永昌', '!demo-login-unconfigured!', 'admin', 1, '', '', '', '普通读者'),
    (2, '25334044', '洪祥', '!demo-login-unconfigured!', 'reader', 1, '', '', '', '普通读者'),
    (3, '25334063', '梁健飞', '!demo-login-unconfigured!', 'reader', 1, '', '', '', '普通读者'),
    (4, '24322075', '廖达雄', '!demo-login-unconfigured!', 'admin', 1, '', '', '', '普通读者');

INSERT OR ROLLBACK INTO books
    (id, code, title, author, category_id, total_count, available_count, is_active) VALUES
    (1, 'DEMO-001', '星港图书馆', '顾小舟', 4, 2, 1, 1),
    (2, 'DEMO-002', '松风拾页', '陆青禾', 5, 1, 0, 1),
    (3, 'DEMO-003', '旧城书房', '林远帆', 6, 1, 1, 0);

-- 补入 15 种金庸作品和 50 种世界名著。新书的可借量等于馆藏量。
WITH catalog(code, title, author, copies) AS (VALUES
    ('JINYONG-001', '射雕英雄传（Legends of the Condor Heroes）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-002', '神雕侠侣（Return of the Condor Heroes）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-003', '倚天屠龙记（The Heaven Sword and the Dragon Sabre）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-004', '天龙八部（Demi-Gods and Semi-Devils）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-005', '笑傲江湖（The Smiling, Proud Wanderer）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-006', '鹿鼎记（The Deer and the Cauldron）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-007', '书剑恩仇录（The Book and the Sword）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-008', '碧血剑（Sword Stained with Royal Blood）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-009', '雪山飞狐（Fox Volant of the Snowy Mountain）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-010', '飞狐外传（The Young Flying Fox）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-011', '连城诀（A Deadly Secret）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-012', '侠客行（Ode to Gallantry）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-013', '白马啸西风（A White Horse Neighs in the Western Wind）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-014', '鸳鸯刀（Mandarin Duck Blades）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('JINYONG-015', '越女剑（Sword of the Yue Maiden）', '金庸（Jin Yong (Louis Cha)）', 16),
    ('CLASSIC-001', '傲慢与偏见（Pride and Prejudice）', '简·奥斯汀（Jane Austen）', 16),
    ('CLASSIC-002', '理智与情感（Sense and Sensibility）', '简·奥斯汀（Jane Austen）', 16),
    ('CLASSIC-003', '爱玛（Emma）', '简·奥斯汀（Jane Austen）', 16),
    ('CLASSIC-004', '简·爱（Jane Eyre）', '夏洛蒂·勃朗特（Charlotte Bronte）', 16),
    ('CLASSIC-005', '呼啸山庄（Wuthering Heights）', '艾米莉·勃朗特（Emily Bronte）', 16),
    ('CLASSIC-006', '小妇人（Little Women）', '路易莎·梅·奥尔科特（Louisa May Alcott）', 16),
    ('CLASSIC-007', '雾都孤儿（Oliver Twist）', '查尔斯·狄更斯（Charles Dickens）', 15),
    ('CLASSIC-008', '远大前程（Great Expectations）', '查尔斯·狄更斯（Charles Dickens）', 15),
    ('CLASSIC-009', '双城记（A Tale of Two Cities）', '查尔斯·狄更斯（Charles Dickens）', 15),
    ('CLASSIC-010', '大卫·科波菲尔（David Copperfield）', '查尔斯·狄更斯（Charles Dickens）', 15),
    ('CLASSIC-011', '圣诞颂歌（A Christmas Carol）', '查尔斯·狄更斯（Charles Dickens）', 15),
    ('CLASSIC-012', '汤姆·索亚历险记（The Adventures of Tom Sawyer）', '马克·吐温（Mark Twain）', 15),
    ('CLASSIC-013', '哈克贝利·费恩历险记（Adventures of Huckleberry Finn）', '马克·吐温（Mark Twain）', 15),
    ('CLASSIC-014', '鲁滨逊漂流记（Robinson Crusoe）', '丹尼尔·笛福（Daniel Defoe）', 15),
    ('CLASSIC-015', '格列佛游记（Gulliver''s Travels）', '乔纳森·斯威夫特（Jonathan Swift）', 15),
    ('CLASSIC-016', '金银岛（Treasure Island）', '罗伯特·路易斯·史蒂文森（Robert Louis Stevenson）', 15),
    ('CLASSIC-017', '爱丽丝梦游仙境（Alice''s Adventures in Wonderland）', '刘易斯·卡罗尔（Lewis Carroll）', 15),
    ('CLASSIC-018', '绿野仙踪（The Wonderful Wizard of Oz）', '莱曼·弗兰克·鲍姆（L. Frank Baum）', 15),
    ('CLASSIC-019', '彼得·潘（Peter Pan）', '詹姆斯·马修·巴里（J. M. Barrie）', 15),
    ('CLASSIC-020', '秘密花园（The Secret Garden）', '弗朗西丝·霍奇森·伯内特（Frances Hodgson Burnett）', 15),
    ('CLASSIC-021', '绿山墙的安妮（Anne of Green Gables）', '露西·莫德·蒙哥马利（L. M. Montgomery）', 15),
    ('CLASSIC-022', '柳林风声（The Wind in the Willows）', '肯尼斯·格雷厄姆（Kenneth Grahame）', 15),
    ('CLASSIC-023', '野性的呼唤（The Call of the Wild）', '杰克·伦敦（Jack London）', 15),
    ('CLASSIC-024', '白牙（White Fang）', '杰克·伦敦（Jack London）', 15),
    ('CLASSIC-025', '白鲸（Moby-Dick）', '赫尔曼·梅尔维尔（Herman Melville）', 15),
    ('CLASSIC-026', '老人与海（The Old Man and the Sea）', '欧内斯特·海明威（Ernest Hemingway）', 15),
    ('CLASSIC-027', '了不起的盖茨比（The Great Gatsby）', '弗朗西斯·斯科特·菲茨杰拉德（F. Scott Fitzgerald）', 15),
    ('CLASSIC-028', '愤怒的葡萄（The Grapes of Wrath）', '约翰·斯坦贝克（John Steinbeck）', 15),
    ('CLASSIC-029', '杀死一只知更鸟（To Kill a Mockingbird）', '哈珀·李（Harper Lee）', 15),
    ('CLASSIC-030', '红字（The Scarlet Letter）', '纳撒尼尔·霍桑（Nathaniel Hawthorne）', 15),
    ('CLASSIC-031', '道林·格雷的画像（The Picture of Dorian Gray）', '奥斯卡·王尔德（Oscar Wilde）', 15),
    ('CLASSIC-032', '巴斯克维尔的猎犬（The Hound of the Baskervilles）', '阿瑟·柯南·道尔（Arthur Conan Doyle）', 15),
    ('CLASSIC-033', '血字的研究（A Study in Scarlet）', '阿瑟·柯南·道尔（Arthur Conan Doyle）', 15),
    ('CLASSIC-034', '基督山伯爵（The Count of Monte Cristo）', '大仲马（Alexandre Dumas）', 15),
    ('CLASSIC-035', '三个火枪手（The Three Musketeers）', '大仲马（Alexandre Dumas）', 15),
    ('CLASSIC-036', '悲惨世界（Les Miserables）', '维克多·雨果（Victor Hugo）', 15),
    ('CLASSIC-037', '巴黎圣母院（The Hunchback of Notre Dame）', '维克多·雨果（Victor Hugo）', 15),
    ('CLASSIC-038', '小王子（The Little Prince）', '安托万·德·圣埃克苏佩里（Antoine de Saint-Exupery）', 15),
    ('CLASSIC-039', '堂吉诃德（Don Quixote）', '米格尔·德·塞万提斯（Miguel de Cervantes）', 15),
    ('CLASSIC-040', '战争与和平（War and Peace）', '列夫·托尔斯泰（Leo Tolstoy）', 15),
    ('CLASSIC-041', '安娜·卡列尼娜（Anna Karenina）', '列夫·托尔斯泰（Leo Tolstoy）', 15),
    ('CLASSIC-042', '复活（Resurrection）', '列夫·托尔斯泰（Leo Tolstoy）', 15),
    ('CLASSIC-043', '罪与罚（Crime and Punishment）', '费奥多尔·陀思妥耶夫斯基（Fyodor Dostoevsky）', 15),
    ('CLASSIC-044', '卡拉马佐夫兄弟（The Brothers Karamazov）', '费奥多尔·陀思妥耶夫斯基（Fyodor Dostoevsky）', 15),
    ('CLASSIC-045', '海底两万里（Twenty Thousand Leagues Under the Sea）', '儒勒·凡尔纳（Jules Verne）', 15),
    ('CLASSIC-046', '红与黑（The Red and the Black）', '司汤达（Stendhal）', 15),
    ('CLASSIC-047', '飘（Gone with the Wind）', '玛格丽特·米切尔（Margaret Mitchell）', 15),
    ('CLASSIC-048', '百年孤独（One Hundred Years of Solitude）', '加夫列尔·加西亚·马尔克斯（Gabriel Garcia Marquez）', 15),
    ('CLASSIC-049', '钢铁是怎样炼成的（How the Steel Was Tempered）', '尼古拉·奥斯特洛夫斯基（Nikolai Ostrovsky）', 15),
    ('CLASSIC-050', '哈姆雷特（Hamlet）', '威廉·莎士比亚（William Shakespeare）', 15)
)
INSERT OR ROLLBACK INTO books
    (code, title, author, category_id, total_count, available_count, is_active)
SELECT code, title, author,
       CASE WHEN code LIKE 'JINYONG-%' THEN 2 ELSE 3 END,
       copies, copies, 1
FROM catalog;

INSERT OR ROLLBACK INTO loans
    (id, book_id, reader_id, borrowed_at, due_at, returned_at,
     operator_id, return_operator_id, borrowed_by, returned_by) VALUES
    (1, 1, 2, '2026-12-01T05:10:00Z', '2026-12-31T05:10:00Z', NULL, 1, NULL, 1, NULL),
    (2, 2, 3, '2026-12-01T05:15:00Z', '2026-12-31T05:15:00Z', NULL, NULL, NULL, 3, NULL),
    (3, 3, 2, '2026-11-30T05:00:00Z', '2026-12-30T05:00:00Z',
     '2026-12-01T05:00:00Z', NULL, 1, 2, 1);

COMMIT;
