-- Compatibility release: C++ continues reading users as its sole difficulty source.
-- Existing history receives cpp through additive defaults, preserving all IDs and counters.
CREATE TABLE subject_learning_state (
    user_id BIGINT NOT NULL REFERENCES users(user_id) ON DELETE CASCADE,
    subject_id TEXT NOT NULL CHECK (subject_id IN ('linux','networking','databases','algorithms','performance')),
    adaptive_level INTEGER NOT NULL DEFAULT 3 CHECK (adaptive_level BETWEEN 1 AND 10),
    unlocked_level INTEGER NOT NULL DEFAULT 3 CHECK (unlocked_level BETWEEN adaptive_level AND 10),
    adaptive_evidence INTEGER NOT NULL DEFAULT 0 CHECK (adaptive_evidence >= 0),
    adaptive_promotion JSONB NOT NULL DEFAULT '{}'::JSONB CHECK (jsonb_typeof(adaptive_promotion) = 'object'),
    PRIMARY KEY (user_id, subject_id)
);

ALTER TABLE sessions ADD COLUMN subject_id TEXT NOT NULL DEFAULT 'cpp'
    CHECK (subject_id IN ('cpp','linux','networking','databases','algorithms','performance'));

ALTER TABLE question_progress ADD COLUMN subject_id TEXT NOT NULL DEFAULT 'cpp'
    CHECK (subject_id IN ('cpp','linux','networking','databases','algorithms','performance'));

ALTER TABLE topic_progress ADD COLUMN subject_id TEXT NOT NULL DEFAULT 'cpp'
    CHECK (subject_id IN ('cpp','linux','networking','databases','algorithms','performance'));

ALTER TABLE skill_evidence ADD COLUMN subject_id TEXT NOT NULL DEFAULT 'cpp'
    CHECK (subject_id IN ('cpp','linux','networking','databases','algorithms','performance'));

ALTER TABLE skill_progress ADD COLUMN subject_id TEXT NOT NULL DEFAULT 'cpp'
    CHECK (subject_id IN ('cpp','linux','networking','databases','algorithms','performance'));

ALTER TABLE user_skill_state ADD COLUMN subject_id TEXT NOT NULL DEFAULT 'cpp'
    CHECK (subject_id IN ('cpp','linux','networking','databases','algorithms','performance'));
