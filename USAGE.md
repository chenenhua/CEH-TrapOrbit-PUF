# CEH Trap-Orbit Hardware Authentication System - Usage Guide

---

## 1. Software Overview

This software is designed to validate a **challenge-response behavioral authentication mechanism** for hardware devices.

It is intended for:

- Device registration (behavior modeling)
- Authentication verification
- Attack simulation (anti-forgery testing)
- Real-time visualization and debugging
- Research and experimental validation

---

## 2. Workflow

1. **Device Registration**
    - Build the behavioral model of the device

2. **Single Authentication**
    - Verify whether the device is genuine

3. **Simulation Attack**
    - Test resistance against forged/simulated responses

4. **Replay Attack**
    - Test resistance against replayed data

5. **Auto Test (20 Rounds)**
    - Batch testing for statistical validation

---

## 3. Key Parameters

- **accept_radius**  
  Threshold for authentication distance (model similarity)

- **total_var**  
  Variation threshold used to detect simulation or flat-response attacks

- **Temperature / Load**  
  Environmental factors affecting device behavior

---

## 4. Visualization Explanation

1. **Orbit Waveform**
    - Displays the dynamic behavioral response of the device

2. **Feature Comparison**
    - Compares predicted features vs. actual measured features

3. **Statistics Chart**
    - Shows pass rate and attack interception rate

---

## 5. Result Interpretation

- **PASS**
    - The device is considered authentic

- **BLOCK**
    - The device is flagged as:
        - Simulated
        - Replayed
        - Forged