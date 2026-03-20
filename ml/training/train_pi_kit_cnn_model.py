# ============================================================
# ROAD EVENT DETECTION — FINAL ROBUST PIPELINE
# ============================================================
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
import seaborn as sns
from collections import Counter # Import Counter

from sklearn.preprocessing import LabelEncoder
from sklearn.model_selection import train_test_split
from sklearn.metrics import classification_report, confusion_matrix

import tensorflow as tf
from tensorflow.keras.layers import (
    Input, Conv1D, MaxPooling1D,
    Flatten, Dense, Concatenate
)
from tensorflow.keras.models import Model

from google.colab import files
# -----------------------------
# CONFIG
# -----------------------------
# -----------------------------
# STEP 1 — Upload & load Excel
# -----------------------------

WINDOW_SIZE = 120
STRIDE = 60
TARGET_PER_CLASS = 50
RANDOM_SEED = 42
STOP_ACCURACY = 0.95

np.random.seed(RANDOM_SEED)
tf.random.set_seed(RANDOM_SEED)

ACC_COLUMNS = [
    "FL_X","FL_Y","FL_Z","FL_G",
    "FR_X","FR_Y","FR_Z","FR_G",
    "RL_X","RL_Y","RL_Z","RL_G",
    "RR_X","RR_Y","RR_Z","RR_G"
]
print("📂 Upload Excel file (.xlsx)")
uploaded = files.upload()
file_name = list(uploaded.keys())[0]

df = pd.read_excel(file_name, engine="openpyxl")
df.columns = df.columns.astype(str).str.strip()

LABEL_COL = "RoadClass_Physics_v3"

print(f"✅ Loaded file: {file_name}")
print("📊 Shape:", df.shape)

for c in ACC_COLUMNS:
    if c not in df.columns:
        raise ValueError(f"❌ Missing accelerometer column: {c}")

df[ACC_COLUMNS] = df[ACC_COLUMNS].apply(pd.to_numeric, errors="coerce")
df = df.dropna(subset=ACC_COLUMNS, how="all")

df[LABEL_COL] = (
    df[LABEL_COL]
    .astype(str)
    .str.strip()
    .str.replace(" ", "", regex=False)
)

if len(df) == 0:
    raise ValueError("❌ Dataset empty after cleaning")

print("✅ Dataset loaded")
print(df[LABEL_COL].value_counts())

# ============================================================
# STEP 2 — LABEL ENCODING
# ============================================================
le = LabelEncoder()
df["label_enc"] = le.fit_transform(df[LABEL_COL])

print("\n🔖 Label mapping:")
for c in le.classes_:
    print(f"{c} → {le.transform([c])[0]}")

# ============================================================
# STEP 3 — EVENT PRIORITY (SAFE)
# ============================================================
desired_priority = ["Pothole", "SpeedBreaker", "RoughRoad", "Normal"]

EVENT_PRIORITY = []
for name in desired_priority:
    matches = [c for c in le.classes_ if c.lower() == name.lower()]
    if matches:
        EVENT_PRIORITY.append(le.transform([matches[0]])[0])

if not EVENT_PRIORITY:
    raise ValueError("❌ No priority classes found")

# ============================================================
# STEP 4 — SLIDING WINDOWS
# ============================================================
def rms(x):
    return np.sqrt(np.mean(x ** 2))

X_signal, X_rms, y = [], [], []

for start in range(0, len(df) - WINDOW_SIZE, STRIDE):
    window = df.iloc[start:start + WINDOW_SIZE]
    labels_present = set(window["label_enc"].values)

    for lbl in EVENT_PRIORITY:
        if lbl in labels_present:
            X_signal.append(window[ACC_COLUMNS].values.astype(np.float32))
            X_rms.append([rms(window[c].values) for c in ACC_COLUMNS])
            y.append(lbl)
            break

X_signal = np.array(X_signal)
X_rms = np.array(X_rms)
y = np.array(y)

print("\n📊 Window distribution:", Counter(y))

# ============================================================
# STEP 5 — TRAIN / TEST SPLIT
# ============================================================
Xs_tr, Xs_te, Xr_tr, Xr_te, y_tr, y_te = train_test_split(
    X_signal, X_rms, y,
    test_size=0.25,
    stratify=y,
    random_state=RANDOM_SEED
)

# ============================================================
# STEP 6 — DATA AUGMENTATION (TRAIN ONLY)
# ============================================================
def add_noise(x, std=0.02):
    return x + np.random.normal(0, std, x.shape)

def scale(x, low=0.9, high=1.1):
    return x * np.random.uniform(low, high)

def time_shift(x, max_shift=5):
    return np.roll(x, np.random.randint(-max_shift, max_shift + 1), axis=0)

def augment(x):
    if np.random.rand() < 0.5:
        x = add_noise(x)
    if np.random.rand() < 0.5:
        x = scale(x)
    if np.random.rand() < 0.3:
        x = time_shift(x)
    return x

Xs_aug, Xr_aug, y_aug = [], [], []

for cls in np.unique(y_tr):
    idx = np.where(y_tr == cls)[0]
    Xs_cls, Xr_cls = Xs_tr[idx], Xr_tr[idx]

    for i in range(len(idx)):
        Xs_aug.append(Xs_cls[i])
        Xr_aug.append(Xr_cls[i])
        y_aug.append(cls)

    needed = TARGET_PER_CLASS - len(idx)
    for _ in range(max(0, needed)):
        i = np.random.randint(len(idx))
        Xs_aug.append(augment(Xs_cls[i]))
        Xr_aug.append(Xr_cls[i])
        y_aug.append(cls)

Xs_aug = np.array(Xs_aug, dtype=np.float32)
Xr_aug = np.array(Xr_aug, dtype=np.float32)
y_aug = np.array(y_aug)

# ============================================================
# STEP 7 — MODEL
# ============================================================
signal_input = Input(shape=(Xs_aug.shape[1], Xs_aug.shape[2]))

x = Conv1D(64, 5, activation="relu")(signal_input)
x = MaxPooling1D(2)(x)
x = Conv1D(128, 5, activation="relu")(x)
x = MaxPooling1D(2)(x)
x = Flatten()(x)

rms_input = Input(shape=(Xr_aug.shape[1],))
x = Concatenate()([x, rms_input])

x = Dense(128, activation="relu")(x)
x = Dense(64, activation="relu")(x)
output = Dense(len(le.classes_), activation="softmax")(x)

model = Model([signal_input, rms_input], output)

model.compile(
    optimizer="adam",
    loss="sparse_categorical_crossentropy",
    metrics=["accuracy"]
)

# ============================================================
# STEP 8 — EARLY STOP CALLBACK
# ============================================================
class StopOnAccuracy(tf.keras.callbacks.Callback):
    def __init__(self, target=0.95):
        super().__init__()
        self.target = target

    def on_epoch_end(self, epoch, logs=None):
        acc = logs.get("accuracy")
        if acc is not None and acc >= self.target:
            print(f"\n🛑 Stopping training — accuracy reached {acc:.4f}")
            self.model.stop_training = True

# ============================================================
# STEP 9 — TRAIN
# ============================================================
model.fit(
    [Xs_aug, Xr_aug],
    y_aug,
    epochs=30,
    batch_size=32,
    validation_data=([Xs_te, Xr_te], y_te),
    callbacks=[StopOnAccuracy(STOP_ACCURACY)],
    verbose=1
)

# ============================================================
# STEP 10 — TEST (FIXED REPORT)
# ============================================================
y_pred = np.argmax(model.predict([Xs_te, Xr_te]), axis=1)

labels_present = np.unique(y_te)
target_names = [le.classes_[i] for i in labels_present]

print("\n📊 Classification Report (REAL TEST DATA):")
print(
    classification_report(
        y_te,
        y_pred,
        labels=labels_present,
        target_names=target_names,
        digits=4,
        zero_division=0
    )
)

# ============================================================
# STEP 11 — CONFUSION MATRIX
# ============================================================
cm = confusion_matrix(y_te, y_pred, labels=labels_present)

plt.figure(figsize=(7,6))
sns.heatmap(
    cm,
    annot=True,
    fmt="d",
    cmap="Blues",
    xticklabels=target_names,
    yticklabels=target_names
)
plt.xlabel("Predicted")
plt.ylabel("True")
plt.title("Confusion Matrix (Real Test Data)")
plt.show()
