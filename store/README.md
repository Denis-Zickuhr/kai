# Kai official store

Add it in **Settings → Store → + Add**, type **File**:

```
https://raw.githubusercontent.com/Denis-Zickuhr/kai/main/store/catalog.yml
```

While working on it, use the full path of `store/catalog.yml`. Kai ships with no provider.

| Package | What it is | Needs |
|---|---|---|
| `kai/jwt-decoder` | header and payload of a JWT as JSON (no signature check) | `python3` |
| `kai/rabbitmq` | management client over the HTTP API (port 15672) | `python3`, the management plugin |

After editing a package (bump its version once published):

```
kai store pack store/packages/kai/<slug>/<version>
kai store index store --catalog store/catalog.yml
```

Tests: `test_official_store`. The RabbitMQ part runs only with `KAI_TEST_RABBITMQ_URL` set, for example against
`docker run --rm -p 15672:15672 rabbitmq:management` and `KAI_TEST_RABBITMQ_URL=http://localhost:15672`.
It creates and deletes objects named `kai-test-*`.
