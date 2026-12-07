-- Inactive storage foundation for HELP-ECONOMY-01. No historical credit.
-- Ownership is derived from the session, not a second independently writable user ID.
CREATE TABLE help_token_grants (
    session_id BIGINT PRIMARY KEY REFERENCES training_completion_receipts(session_id),
    granted_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE help_answer_reveals (
    session_id BIGINT NOT NULL REFERENCES sessions(id),
    question_id TEXT NOT NULL,
    content_revision TEXT NOT NULL,
    token_cost SMALLINT NOT NULL CHECK (token_cost IN (0, 1)),
    opened_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (session_id, question_id, content_revision),
    FOREIGN KEY (question_id, content_revision)
        REFERENCES question_content_revisions(question_id, content_revision)
);

-- Exactly one zero-cost first disclosure can be recorded per training.
CREATE UNIQUE INDEX help_answer_reveals_free_idx ON help_answer_reveals(session_id)
    WHERE token_cost = 0;
