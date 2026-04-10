<<<<<<< HEAD
<<<<<<< HEAD
# pbl-max-flow
jj
=======
=======
>>>>>>> 3d8890f9558e782c23f0cb365770454e2333132e
# Relabel-to-Front Max Flow Visualizer

This project uses:
- **C** for the Relabel-to-Front maximum flow algorithm
- **Flask** as a thin local bridge between the browser and the compiled C program
- **HTML/CSS/JavaScript + Cytoscape.js** for visualization

## Dataset format
Each dataset file should look like this:

```txt
n m
source
sink
u v capacity
u v capacity
...
```

Example:

```txt
4 5
0
3
0 1 10
0 2 5
1 2 15
1 3 10
2 3 10
```

Notes:
- Self-loops are ignored.
- Parallel edges are merged by adding their capacities.
- Runtime is measured only for the algorithm itself.

## Run locally

### 1. Compile the C program

```bash
gcc -O2 -std=c11 maxflow.c -o maxflow.exe
```

### 2. Install Flask

```bash
pip install flask
```

### 3. Start the local server

```bash
python server.py
```

### 4. Open the app
Open the local address shown by Flask in your browser.

## What the UI shows
- number of nodes
- edge count
- source and sink
- maximum flow
- runtime in milliseconds
- number of push and relabel operations
- graph visualization with labels in the form `flow / capacity`

## Report-ready technical description
The Relabel-to-Front algorithm is a push-relabel maximum flow method. It starts from a preflow, assigns heights to vertices, pushes excess flow along admissible edges, and relabels vertices when no admissible edge exists. The algorithm continues until every intermediate vertex has zero excess. The value of the maximum flow is then the total flow sent out of the source.

<<<<<<< HEAD
>>>>>>> 93d3e84a38ddf27742c26678388d9248be51ffad
=======
>>>>>>> 3d8890f9558e782c23f0cb365770454e2333132e
