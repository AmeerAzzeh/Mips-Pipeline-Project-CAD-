# ---------------------------------------------------------------------------
# Stage 1: compile the C++ engine and run its unit tests (build fails if any
# test fails). Static libstdc++ so the binary only needs glibc at runtime.
# ---------------------------------------------------------------------------
FROM python:3.12-slim-bookworm AS build
RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY cpp_engine ./cpp_engine
COPY tests ./tests
RUN mkdir -p cpp_engine/build \
 && g++ -std=c++17 -O2 -Wall -Wextra -static-libstdc++ -static-libgcc -Icpp_engine/include \
        cpp_engine/src/*.cpp -o cpp_engine/build/mips_engine \
 && g++ -std=c++17 -O1 -Icpp_engine/include -Itests \
        $(ls cpp_engine/src/*.cpp | grep -v main.cpp) tests/*.cpp -o /tmp/mips_tests \
 && /tmp/mips_tests

# ---------------------------------------------------------------------------
# Stage 2: slim runtime with Flask + Gunicorn
# ---------------------------------------------------------------------------
FROM python:3.12-slim-bookworm
ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    PORT=10000 \
    MIPS_ENGINE_PATH=/app/cpp_engine/build/mips_engine
WORKDIR /app
COPY requirements.txt ./
RUN pip install --no-cache-dir -r requirements.txt
COPY backend ./backend
COPY frontend ./frontend
COPY examples ./examples
COPY tests/test_api.py ./tests/test_api.py
COPY --from=build /src/cpp_engine/build/mips_engine ./cpp_engine/build/mips_engine
# Smoke test: the API tests must pass inside the final image
RUN python tests/test_api.py \
 && useradd --create-home appuser
USER appuser
EXPOSE 10000
HEALTHCHECK --interval=30s --timeout=5s --start-period=10s \
  CMD python -c "import os,urllib.request; urllib.request.urlopen('http://127.0.0.1:%s/api/health' % os.environ.get('PORT','10000'))" || exit 1
CMD ["sh", "-c", "exec gunicorn --chdir backend --bind 0.0.0.0:${PORT} --workers 2 --threads 4 --timeout 60 --access-logfile - app:app"]
