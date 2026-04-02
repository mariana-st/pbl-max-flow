import csv
import json
import subprocess
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent
EXECUTABLE = BASE_DIR / "maxflow.exe"
DATASETS_DIR = BASE_DIR / "datasets"
OUTPUT_CSV = BASE_DIR / "results_algorithm_only.csv"


def main():
    if not EXECUTABLE.exists():
        print(f"Executable not found: {EXECUTABLE}")
        return

    if not DATASETS_DIR.exists():
        print(f"Datasets folder not found: {DATASETS_DIR}")
        return

    dataset_files = sorted(DATASETS_DIR.glob("*.txt"))
    if not dataset_files:
        print("No .txt dataset files found.")
        return

    rows = []

    for dataset in dataset_files:
        print(f"Running: {dataset.name}")

        completed = subprocess.run(
            [str(EXECUTABLE), str(dataset)],
            capture_output=True,
            text=True
        )

        if completed.returncode != 0:
            rows.append({
                "file": dataset.name,
                "max_flow": "",
                "algorithm_time_ms": "",
                "algorithm_memory_mb": "",
                "status": completed.stderr.strip() or "error"
            })
            continue

        try:
            data = json.loads(completed.stdout)
        except json.JSONDecodeError:
            rows.append({
                "file": dataset.name,
                "max_flow": "",
                "algorithm_time_ms": "",
                "algorithm_memory_mb": "",
                "status": "invalid json"
            })
            continue

        rows.append({
            "file": dataset.name,
            "max_flow": data.get("max_flow", ""),
            "algorithm_time_ms": data.get("runtime_ms", ""),
            "algorithm_memory_mb": data.get("algorithm_memory_mb", ""),
            "status": "ok"
        })

    with open(OUTPUT_CSV, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(
            f,
            fieldnames=[
                "file",
                "max_flow",
                "algorithm_time_ms",
                "algorithm_memory_mb",
                "status"
            ]
        )
        writer.writeheader()
        writer.writerows(rows)

    print(f"Saved results to: {OUTPUT_CSV}")


if __name__ == "__main__":
    main()