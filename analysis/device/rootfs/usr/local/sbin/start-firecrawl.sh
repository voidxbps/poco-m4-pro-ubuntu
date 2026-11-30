#!/bin/sh
# Firecrawl self-hosted stack for the fleur phone (no Docker).
# Requires: node22 (/opt/node22), Rust native module, redis, postgres,
# and the sysvshm.so shim (kernel has no SysV IPC).
export PATH=/root/.cargo/bin:/opt/go/bin:/opt/node22/bin:/usr/local/bin:/usr/bin:/bin
export TMPDIR=/data/local/tmp
export HOME=/root
export GOPATH=/root/go
export GOMODCACHE=/root/go/pkg/mod

# --- Redis ---
if ! redis-cli ping >/dev/null 2>&1; then
    redis-server --daemonize yes
fi

# --- PostgreSQL (needs shim: kernel shmget() -> ENOSYS) ---
if ! psql -h 127.0.0.1 -U postgres -tAc 'select 1' >/dev/null 2>&1; then
    if [ ! -s /var/lib/postgresql/12/main/PG_VERSION ]; then
        rm -rf /var/lib/postgresql/12/main
        mkdir -p /var/lib/postgresql/12/main
        chown -R postgres:postgres /var/lib/postgresql/12/main
        su postgres -c "LD_PRELOAD=/usr/local/lib/sysvshm.so /usr/lib/postgresql/12/bin/initdb -D /var/lib/postgresql/12/main -A trust" >/var/log/fc-initdb.log 2>&1
        echo "shared_buffers = 16MB" >> /var/lib/postgresql/12/main/postgresql.conf
        echo "max_connections = 40" >> /var/lib/postgresql/12/main/postgresql.conf
    fi
    su postgres -c "LD_PRELOAD=/usr/local/lib/sysvshm.so /usr/lib/postgresql/12/bin/pg_ctl -D /var/lib/postgresql/12/main -l /var/lib/postgresql/12/main/server.log -o '-c listen_addresses=127.0.0.1' start" >/dev/null 2>&1
fi

# --- Firecrawl API ---
export REDIS_URL=redis://127.0.0.1:6379
export REDIS_RATE_LIMIT_URL=redis://127.0.0.1:6379
export POSTGRES_HOST=127.0.0.1
export POSTGRES_PORT=5432
export POSTGRES_USER=postgres
export POSTGRES_PASSWORD=postgres
export POSTGRES_DB=postgres
export PORT=${PORT:-3002}
export HOST=${HOST:-0.0.0.0}
export NUQ_RABBITMQ_URL=amqp://guest:guest@[::1]:5672
unset NUQ_BACKEND FDB_CLUSTER_FILE

cd /data/firecrawl/apps/api || exit 1
# Build once if dist is missing, then run prebuilt harness (skips npm install).
[ -f dist/src/main.js ] || pnpm build
exec node dist/src/main.js harness --start-built
