# Mixed-subject runtime load

Run only against a disposable local PostgreSQL database. The existing runtime HTTP smoke launches a loopback bot with a synthetic Telegram token and a silent proxy; it never uses production credentials. Linux is enabled only for the initial test process.

```sh
TEST_DATABASE_URL=postgresql://USER:PASSWORD@localhost:5432/DISPOSABLE_DB \
  SUBJECT_LOAD_USERS=32 SUBJECT_LOAD_CONCURRENCY=8 \
  node tests/runtime_http_smoke.mjs ./build/cc_recall_bot ./build/telegram_share_tests
```

Default CI workload: 8 synthetic users, 4 concurrent user flows, 2 HTTP workers (existing runtime fixture). Each flow starts both subjects, submits and replays a guarded answer, switches active subject, rejects a stale answer, resumes the parked session, and checks subject attempt counters, shared XP and durable row counts. The test emits a `SUBJECT_LOAD` JSON line with per-route p50/p95/p99/max latency, request count, failures, throughput and maximum serialized saved snapshot size. Expected conflict responses are not failures. Throughput is end-to-end and includes database fixture assertions; it is not a saturation benchmark. No latency SLO is asserted on shared CI runners.

This is a bounded concurrency regression, not a production capacity certification. Bank-growth benchmarking, long soak, resource profiling and calibrated capacity targets require a separate controlled environment and representative content volumes. The script does not enable Linux in deployment configuration.
