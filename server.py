import json
import subprocess
import tempfile
from pathlib import Path

from flask import Flask, jsonify, request, send_from_directory

BASE_DIR = Path(__file__).resolve().parent
STATIC_DIR = BASE_DIR / "static"
EXECUTABLE = BASE_DIR / ("maxflow.exe" if __import__('os').name == 'nt' else "maxflow")

app = Flask(__name__, static_folder=str(STATIC_DIR), static_url_path="/static")


@app.route("/")
def index():
    return send_from_directory(STATIC_DIR, "index.html")


@app.route("/run", methods=["POST"])
def run_algorithm():
    if "file" not in request.files:
        return jsonify({"error": "No dataset file was uploaded."}), 400

    uploaded = request.files["file"]
    if not uploaded.filename:
        return jsonify({"error": "The uploaded file has no name."}), 400

    if not EXECUTABLE.exists():
        return jsonify({
            "error": f"The C executable was not found at {EXECUTABLE.name}. Compile maxflow.c first."
        }), 500

    with tempfile.TemporaryDirectory() as temp_dir:
        temp_path = Path(temp_dir) / uploaded.filename
        uploaded.save(temp_path)

        try:
            completed = subprocess.run(
                [str(EXECUTABLE), str(temp_path)],
                capture_output=True,
                text=True,
                check=False,
                cwd=str(BASE_DIR),
            )
        except OSError as exc:
            return jsonify({"error": f"Failed to execute the C program: {exc}"}), 500

        if completed.returncode != 0:
            return jsonify({
                "error": completed.stderr.strip() or "The C program exited with an error.",
                "stdout": completed.stdout,
            }), 400

        try:
            result = json.loads(completed.stdout)
        except json.JSONDecodeError:
            return jsonify({
                "error": "The C program did not return valid JSON.",
                "stdout": completed.stdout,
                "stderr": completed.stderr,
            }), 500

    return jsonify(result)


@app.route("/health")
def health():
    return jsonify({"status": "ok"})


if __name__ == "__main__":
    app.run(debug=False)
