# Linux: controlled pilot rollout

Linux is a small pilot bank (18 cards, three skills), not a complete Linux course. C++ remains the default subject. System Design remains separate. The pilot is enabled by default in the release binary and Compose. An explicit flag of 0 disables discovery and new starts.

## Preconditions

- CI is green on the release commit, including the browser test and the real mixed-subject HTTP test. Inspect the `SUBJECT_LOAD` line; it is a concurrency regression, not a production capacity target.
- Deploy the tested, immutable image using the existing release process. Confirm the deployed revision and readiness.
- Ensure the **host's actual Compose file** includes `MINI_APP_LINUX_ENABLED: ${MINI_APP_LINUX_ENABLED:-1}` under the bot environment. Updating GitHub alone does not update a separate deployment directory. Retain host-specific settings, secrets, image digest and volumes. Do not print resolved Compose configuration containing credentials.
- Use the existing database backup/restore procedure. No schema or database migration is required specifically for this flag.

## Enable on the approved host

The new binary enables Linux even with an older Compose file that does not pass the flag. If the host explicitly sets the flag to 0, set it to 1 in the private `.env` file without adding duplicate keys. Recreate only the bot using the same project name, environment file and Compose files used by the existing deployment. For the prebuilt host layout, from its deployment directory:

```sh
docker compose --env-file .env -f compose.yaml -f host.compose.yaml up -d --no-deps --no-build --pull never bot
curl -fsS http://127.0.0.1:8081/health/ready
```

Use the actual project name if it differs from the default. The root development Compose uses its own configuration and local port; do not mix these layouts.

## Acceptance checks

Open the Mini App from Telegram, preferably using a separate test account. Confirm C++ remains available, Linux is listed, and its topics, modes, levels and skills are Linux-specific. Start a Linux training, answer a card, switch to C++, resume the saved Linux training, and confirm the C++ learning counters remain unchanged while account XP is shared. Reload and verify the saved session survives. Confirm daily practice, coding, curriculum and presets remain C++-only; System Design retains its access policy.

Monitor readiness, server error rate, database pool/executor pressure, latency and existing alerts. Stop rollout if there is an unexplained regression. Record the release revision, observed results and load metrics before broad announcement.

## Disable

Set the same flag to `0` and recreate only the bot with the same image and Compose arguments. Discovery and new Linux starts are disabled; existing Linux sessions and progress are retained. Do not drop the database or roll back to a binary that cannot load Linux snapshots merely to disable the subject. Existing sessions remain resumable through the server API; the selector may be hidden when Linux is disabled.

## Remaining limits

The pilot has no separate Linux theory/reference catalog, daily practice or subject-specific presets. The current load regression does not establish production capacity, bank-growth scaling or long-duration resource bounds.
