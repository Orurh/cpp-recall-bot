-- Match ValidateAdaptiveLevelState and the legacy C++ difficulty schema.
ALTER TABLE subject_learning_state
    DROP CONSTRAINT subject_learning_state_adaptive_evidence_check,
    ADD CONSTRAINT subject_learning_state_adaptive_evidence_check
        CHECK (adaptive_evidence BETWEEN -3 AND 3);
