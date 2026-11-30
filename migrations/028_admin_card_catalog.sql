-- Catalog feedback has an exact card snapshot but no training session.
ALTER TABLE card_feedback ALTER COLUMN session_id DROP NOT NULL;
ALTER TABLE card_feedback DROP CONSTRAINT card_feedback_phase_check;
ALTER TABLE card_feedback ADD CONSTRAINT card_feedback_phase_check
    CHECK ((phase IN ('question', 'feedback') AND session_id IS NOT NULL)
        OR (phase = 'catalog' AND session_id IS NULL));

CREATE TABLE card_owner_reviews (
    user_id BIGINT NOT NULL REFERENCES users(user_id),
    question_id TEXT NOT NULL,
    content_revision TEXT NOT NULL,
    reviewed_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (user_id, question_id, content_revision),
    FOREIGN KEY (question_id, content_revision)
        REFERENCES question_content_revisions(question_id, content_revision)
);
CREATE INDEX idx_card_feedback_question_open ON card_feedback(question_id)
    WHERE status IN ('new', 'in_review');
