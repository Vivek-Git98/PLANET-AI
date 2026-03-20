# 📤 How to Upload PLANET-AI to GitHub
## Step-by-Step Guide

---

## STEP 1 — Create GitHub Account (if needed)
Go to https://github.com → Sign Up → verify email

---

## STEP 2 — Create a New Repository

1. Click the **+** button (top right) → **New repository**
2. Fill in:
   - **Repository name:** `PLANET-AI`
   - **Description:** `Predictive Learning and Networked Edge Technologies for AI Mobility`
   - **Visibility:** Public ✅ (so others can see your hackathon project)
   - **Do NOT** check "Add a README file" (we already have one)
3. Click **Create repository**

---

## STEP 3 — Install Git (if not installed)

**Windows:** Download from https://git-scm.com/download/win

**macOS:**
```bash
brew install git
```

**Ubuntu/Linux:**
```bash
sudo apt install git
```

---

## STEP 4 — Configure Git (first time only)
```bash
git config --global user.name "Your Name"
git config --global user.email "your@email.com"
```

---

## STEP 5 — Extract the ZIP & Upload

### Option A — Using Git (recommended)

```bash
# 1. Extract the downloaded ZIP file
# You'll see a folder called PLANET-AI/

# 2. Open terminal, navigate into the folder
cd PLANET-AI

# 3. Initialize git repo
git init

# 4. Add all files
git add .

# 5. Commit
git commit -m "feat: initial PLANET-AI release — GCP x KFUPM Hackathon 2025"

# 6. Set main branch
git branch -M main

# 7. Link to your GitHub repo (replace YOUR_USERNAME)
git remote add origin https://github.com/YOUR_USERNAME/PLANET-AI.git

# 8. Push!
git push -u origin main
```

### Option B — GitHub Desktop (easier, no terminal)

1. Download GitHub Desktop: https://desktop.github.com
2. Open it → **File → Add Local Repository**
3. Select your `PLANET-AI` folder
4. Click **Publish repository** → choose visibility → **Publish**

### Option C — Upload via GitHub Website (simplest)

1. On your new empty repo page, click **uploading an existing file**
2. Drag and drop ALL files from the `PLANET-AI` folder
3. Write commit message: `Initial PLANET-AI release`
4. Click **Commit changes**
> ⚠️ Note: GitHub website upload has a 100-file limit. Use Git or GitHub Desktop for all files.

---

## STEP 6 — Verify Your Repo

After uploading, your GitHub repo should show:
```
PLANET-AI/
├── README.md         ← Beautiful README with badges appears automatically
├── edge/
├── cloud/
├── ml/
├── dashboards/
├── docs/
└── ...
```

The README will render automatically as the repo homepage.

---

## STEP 7 — Add Topics (makes it discoverable)

On your repo page:
1. Click the ⚙️ gear icon next to **About**
2. Add topics: `esp32`, `road-safety`, `iot`, `machine-learning`, `google-cloud`, `vertex-ai`, `v2v`, `digital-twin`, `embedded`, `python`
3. Click **Save changes**

---

## STEP 8 — Share Your Repo

Your repo URL will be:
```
https://github.com/YOUR_USERNAME/PLANET-AI
```

Share this link with:
- Hackathon judges / evaluators
- LinkedIn post
- Your portfolio

---

## FINAL FILE STRUCTURE ON GITHUB

```
PLANET-AI/
│
├── README.md                              ← Project homepage
├── LICENSE                                ← MIT License
├── CONTRIBUTING.md                        ← How to contribute
├── .gitignore                             ← Files to ignore
│
├── edge/
│   ├── README.md
│   ├── pi_kit_master/
│   │   ├── Pi_Kit_Master_V2V.cpp          ← Main firmware (V2V + GPS + Cloud)
│   │   └── Pi_Kit_Master_Basic.cpp        ← Basic firmware
│   ├── pi_pod/
│   │   ├── Pi_Pod_Universal_V2V.cpp       ← Universal slave V2V
│   │   └── Pi_Kit_Slave.cpp               ← Basic slave
│   └── edge_model/
│       └── edgemodel_pi_pod_pi_kit.cpp    ← On-device TFLite inference
│
├── cloud/
│   ├── README.md
│   ├── ingestion/
│   │   ├── main.py                        ← BigQuery Cloud Run function
│   │   └── requirements.txt
│   └── inference/
│       ├── main.py                        ← Vertex AI inference pipeline
│       └── requirements.txt
│
├── ml/
│   ├── training/
│   │   ├── train_pi_kit_cnn_model.py      ← CNN training (4-node, Colab)
│   │   ├── train_edge_model_single_sensor.py
│   │   └── train_edge_model_colab.py
│   └── models/
│       ├── README.md
│       ├── road_event_cnn_int8.tflite     ← Pre-trained TFLite model
│       ├── road_event_cnn_model.h         ← Arduino header
│       ├── label_encoder.pkl
│       └── model_metadata.pkl
│
├── dashboards/
│   ├── README.md
│   ├── v2v_collision_dashboard.html       ← V2V Leaflet dashboard
│   └── pi_pod_google_map_dashboard.html   ← Google Maps hazard dashboard
│
├── docs/
│   ├── architecture.md
│   ├── deployment.md
│   └── api_reference.md
│
└── .github/
    └── workflows/
        └── ci.yml                         ← Auto CI on every push
```

---

## TROUBLESHOOTING

| Problem | Solution |
|---|---|
| `git push` asks for password | Use Personal Access Token instead — Settings → Developer settings → Tokens |
| File too large (>100MB) | Add to `.gitignore` or use Git LFS |
| Repo shows wrong files | Run `git status` to check what's tracked |
| README not showing | Make sure file is named exactly `README.md` |
