# Deploying to Render (public HTTPS URL)

The project ships with a production **Dockerfile** and a **render.yaml** Blueprint. Render builds the
image, which compiles the C++ engine with g++ and runs all tests, and then serves the app with
Gunicorn at `https://<your-service>.onrender.com`. Nothing has to be compiled by hand on the server.

## What the production setup does

| Requirement | How it is met |
|---|---|
| C++ compiled during the build | Stage 1 of the Dockerfile runs `g++ … -static-libstdc++` |
| Tests guard the deploy | The C++ tests (stage 1) and API tests (stage 2) must pass, or the build fails |
| Gunicorn, 0.0.0.0, `$PORT` | `gunicorn --chdir backend --bind 0.0.0.0:${PORT} app:app` |
| Engine path in production | `MIPS_ENGINE_PATH=/app/cpp_engine/build/mips_engine` (no Windows paths) |
| Static frontend | Flask serves `frontend/` (`/`, `/css/…`, `/js/…`) |
| Health check | `GET /api/health` (used by Render and by the Docker `HEALTHCHECK`) |
| No state on disk | The engine is stateless: each request is one process call, and nothing is written to disk |

## Step 1 — Put the project on GitHub

1. Create a free account at <https://github.com> if you don't have one.
2. Click **New repository**, name it e.g. `mips-pipeline-simulator`, and choose **Public**. Do **not** add a README (the project already has one).
3. In a terminal inside the project folder (the repository is already initialised with a first commit), run:

```powershell
git remote add origin https://github.com/<your-username>/mips-pipeline-simulator.git
```

```powershell
git push -u origin main
```

Git will ask you to sign in to GitHub in the browser the first time.

## Step 2 — Create the Render service

**Option A: Blueprint (uses render.yaml)**

1. Sign in at <https://render.com> with your GitHub account.
2. **New → Blueprint**, select your repository, and click **Apply**. Render reads `render.yaml` (Docker runtime,
   free plan, health check `/api/health`, auto-deploy on every push).

**Option B: Manual Web Service**

1. **New → Web Service** and connect your GitHub repository.
2. Runtime: **Docker** (detected from the Dockerfile). Instance type: **Free**.
3. Advanced → Health Check Path: `/api/health`.
4. Click **Create Web Service**.

No environment variables are required. Render sets `PORT` automatically.

## Step 3 — Wait for the build and verify

The first build takes about 3–6 minutes (installing g++, compiling, and running 46 C++ tests and 9 API tests).
In the **Logs** tab you should see `46 passed, 0 failed` and finally `Listening at: http://0.0.0.0:10000`.

Then check:

* `https://<your-service>.onrender.com/api/health` returns `{"engine":true,"status":"ok"}`
* the main page loads, *C++ engine ready* is green, and the lecture example shows 23 / 13 / 15 / 11 cycles.

## Notes

* **Free plan sleep:** free Render services sleep after about 15 minutes without traffic. The first visit
  afterwards takes 30–60 seconds to wake up, so open the link a minute before your presentation.
* **Updates:** every `git push` to `main` triggers a new deploy automatically.
* **Local Docker test** (optional, requires Docker Desktop):

```powershell
docker build -t mips-sim .
```

```powershell
docker run -p 10000:10000 mips-sim
```
