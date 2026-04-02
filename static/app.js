const fileInput = document.getElementById('fileInput');
const runButton = document.getElementById('runButton');
const statusEl = document.getElementById('status');
const positiveFlowOnly = document.getElementById('positiveFlowOnly');

const prevStepBtn = document.getElementById('prevStep');
const playPauseBtn = document.getElementById('playPause');
const nextStepBtn = document.getElementById('nextStep');
const speedControl = document.getElementById('speedControl');
const stepInfoEl = document.getElementById('stepInfo');
const currentOperationEl = document.getElementById('currentOperation');
const animationBadgeEl = document.getElementById('animationBadge');

let latestResult = null;
let cy = null;

let animationSteps = [];
let currentStepIndex = 0;
let playbackTimer = null;
let isPlaying = false;

const MAX_TEXT_STEPS_TO_SHOW = 200;
const MAX_GRAPH_EDGES = 1500;
const MAX_GRAPH_NODES = 120;

function setText(id, value) {
  document.getElementById(id).textContent = value;
}

function roleName(node, data) {
  if (node.id === data.source) return `Central Warehouse (${node.id})`;
  if (node.id === data.sink) return `Retail Store (${node.id})`;
  return `Distribution Center ${node.id}`;
}

function updateSummary(data) {
  const distributionCenters = Math.max(0, data.nodes - 2);
  setText('maxFlow', data.max_flow);
  setText('runtime', `${Number(data.runtime_ms).toFixed(3)} ms`);
  setText('nodeMix', `1 / ${distributionCenters} / 1`);
  setText('edges', data.effective_edges);
  setText('rawEdgesLine', `from ${data.raw_edges} roads in file`);
  setText('algorithmName', 'Relabel-to-Front');
  setText('sourceName', `Central Warehouse (${data.source})`);
  setText('sinkName', `Retail Store (${data.sink})`);
  setText('pushes', data.pushes);
  setText('relabels', data.relabels);
  setText('movesToFront', data.move_to_fronts);
  setText(
    'activeOrder',
    data.active_order.length
      ? data.active_order.map((id) => `DC-${id}`).join(' → ')
      : 'No internal vertices'
  );

  const nodeStateList = document.getElementById('nodeStateList');
  nodeStateList.innerHTML = '';
  data.node_states.forEach((node) => {
    const card = document.createElement('div');
    card.className = 'node-state-item';
    card.innerHTML = `
      <strong>${roleName(node, data)}</strong>
      <span>height = ${node.height}</span>
      <span>excess = ${node.excess}</span>
    `;
    nodeStateList.appendChild(card);
  });

  const stepList = document.getElementById('stepList');
  stepList.innerHTML = '';

  const shownSteps = data.steps.slice(0, MAX_TEXT_STEPS_TO_SHOW);
  shownSteps.forEach((step) => {
    const item = document.createElement('li');
    item.textContent = step;
    stepList.appendChild(item);
  });

  const hiddenCount = Math.max(0, data.steps.length - shownSteps.length);
  setText(
    'stepMeta',
    `${shownSteps.length} shown / ${data.steps.length} logged steps` +
      `${hiddenCount ? ` · ${hiddenCount} hidden for performance` : ''}` +
      `${data.steps_truncated ? ' · truncated' : ''}`
  );
  setText('stepMetaPill', `steps: ${data.steps.length}`);
}

function buildElementsFromEdgeList(data, edgesForRender, nodeStatesForRender) {
  const elements = [];

  nodeStatesForRender.forEach((node) => {
    const role = node.id === data.source ? 'source' : (node.id === data.sink ? 'sink' : 'center');
    elements.push({
      data: {
        id: String(node.id),
        label: `${roleName(node, data)}\nh=${node.height}\ne=${node.excess}`,
        role,
      },
    });
  });

  edgesForRender.forEach((edge, index) => {
    elements.push({
      data: {
        id: `e${index}`,
        source: String(edge.from),
        target: String(edge.to),
        label: `${edge.flow} / ${edge.capacity} trucks/day`,
        flow: edge.flow,
      },
    });
  });

  return elements;
}

function getEdgesForRenderFromSnapshot(data, snapshot) {
  const forcePositiveOnly = snapshot.edges.length > MAX_GRAPH_EDGES;
  return (positiveFlowOnly.checked || forcePositiveOnly)
    ? snapshot.edges.filter((edge) => edge.flow > 0)
    : snapshot.edges;
}

function getEdgesForRenderFinal(data) {
  const forcePositiveOnly = data.edges.length > MAX_GRAPH_EDGES;
  return (positiveFlowOnly.checked || forcePositiveOnly)
    ? data.edges.filter((edge) => edge.flow > 0)
    : data.edges;
}

function buildCytoscape(elements, useGrid) {
  if (cy) cy.destroy();

  cy = cytoscape({
    container: document.getElementById('cy'),
    elements,
    style: [
      {
        selector: 'node',
        style: {
          label: 'data(label)',
          'text-wrap': 'wrap',
          'text-max-width': 120,
          'text-valign': 'center',
          'text-halign': 'center',
          color: '#4a333b',
          'background-color': '#D6A3B1',
          'border-width': 2,
          'border-color': '#b88395',
          width: 84,
          height: 84,
          'font-size': 11,
          padding: '8px',
        },
      },
      {
        selector: 'node[role = "source"]',
        style: {
          'background-color': '#F4B6C2',
          'border-color': '#cc7f95',
          shape: 'round-rectangle',
          width: 108,
          height: 92,
        },
      },
      {
        selector: 'node[role = "sink"]',
        style: {
          'background-color': '#EAB8D1',
          'border-color': '#bf7f9d',
          shape: 'round-rectangle',
          width: 108,
          height: 92,
        },
      },
      {
        selector: 'node.highlight',
        style: {
          'border-width': 6,
          'border-color': '#d88aa6',
        },
      },
      {
        selector: 'edge',
        style: {
          'curve-style': 'bezier',
          'target-arrow-shape': 'triangle',
          'line-color': '#D6A3B1',
          'target-arrow-color': '#D6A3B1',
          width: 2,
          label: 'data(label)',
          'font-size': 10,
          'text-background-color': '#ffffff',
          'text-background-opacity': 0.9,
          'text-background-padding': 3,
          'text-rotation': 'autorotate',
          color: '#4a333b',
        },
      },
      {
        selector: 'edge[flow > 0]',
        style: {
          width: 4,
          'line-color': '#F4B6C2',
          'target-arrow-color': '#F4B6C2',
        },
      },
      {
        selector: 'edge.highlight',
        style: {
          width: 6,
          'line-color': '#d88aa6',
          'target-arrow-color': '#d88aa6',
        },
      },
    ],
    layout: {
      name: useGrid ? 'grid' : 'cose',
      animate: false,
      fit: true,
      padding: 28,
    },
  });
}

function showGraphSkippedMessage(data) {
  if (cy) {
    cy.destroy();
    cy = null;
  }

  const cyContainer = document.getElementById('cy');
  const positiveFlowEdges = data.edges.filter((edge) => edge.flow > 0).length;

  cyContainer.innerHTML = `
    <div style="
      height: 100%;
      display: flex;
      align-items: center;
      justify-content: center;
      text-align: center;
      padding: 32px;
      color: #8f6a75;
      font-size: 18px;
      line-height: 1.6;
    ">
      <div>
        <strong>Graph visualization skipped for performance.</strong><br>
        This dataset is too large to render smoothly in the browser.<br><br>
        Nodes: ${data.node_states.length}<br>
        Roads returned: ${data.edges.length}<br>
        Roads with positive flow: ${positiveFlowEdges}<br><br>
        The max flow, runtime, and summary are still shown above.
      </div>
    </div>
  `;
}

function drawFinalGraph(data) {
  const cyContainer = document.getElementById('cy');
  cyContainer.innerHTML = '';
  const edgesForRender = getEdgesForRenderFinal(data);
  const elements = buildElementsFromEdgeList(data, edgesForRender, data.node_states);
  buildCytoscape(elements, data.nodes > 80);
}

function resetPlayback() {
  if (playbackTimer) {
    clearInterval(playbackTimer);
    playbackTimer = null;
  }
  isPlaying = false;
  playPauseBtn.textContent = 'Play';
}

function setAnimationAvailability(enabled, label) {
  animationBadgeEl.textContent = label;
  prevStepBtn.disabled = !enabled;
  nextStepBtn.disabled = !enabled;
  playPauseBtn.disabled = !enabled;
  speedControl.disabled = !enabled;
}

function updateAnimationMeta(step, index, total) {
  stepInfoEl.textContent = `Step ${total ? index + 1 : 0} / ${total}`;
  currentOperationEl.textContent = step ? step.description : 'No animation loaded.';
}

function renderAnimationStep(index) {
  if (!latestResult || !animationSteps.length || !cy) return;

  const step = animationSteps[index];
  updateAnimationMeta(step, index, animationSteps.length);

  step.node_states.forEach((node) => {
    const cyNode = cy.getElementById(String(node.id));
    if (!cyNode || cyNode.empty()) return;
    cyNode.data('label', `${roleName(node, latestResult)}\nh=${node.height}\ne=${node.excess}`);
    cyNode.removeClass('highlight');
  });

  cy.edges().forEach((edge) => {
    edge.removeClass('highlight');
  });

  const edgesToShow = getEdgesForRenderFromSnapshot(latestResult, step);
  const edgeMap = new Map(
    edgesToShow.map((edge) => [`${edge.from}-${edge.to}`, edge])
  );

  cy.edges().forEach((edge) => {
    const key = `${edge.source().id()}-${edge.target().id()}`;
    const item = edgeMap.get(key);
    if (!item) {
      edge.style('display', 'none');
    } else {
      edge.style('display', 'element');
      edge.data('label', `${item.flow} / ${item.capacity} trucks/day`);
      edge.data('flow', item.flow);
    }
  });

  if (step.highlight_node >= 0) {
    const node = cy.getElementById(String(step.highlight_node));
    if (node && !node.empty()) node.addClass('highlight');
  }

  if (step.highlight_u >= 0 && step.highlight_v >= 0) {
    const edge = cy.edges().filter((e) =>
      e.source().id() === String(step.highlight_u) &&
      e.target().id() === String(step.highlight_v)
    );
    if (edge && edge.length) edge.addClass('highlight');
  }
}

function playAnimation() {
  if (!animationSteps.length) return;
  resetPlayback();
  isPlaying = true;
  playPauseBtn.textContent = 'Pause';

  playbackTimer = setInterval(() => {
    if (currentStepIndex >= animationSteps.length - 1) {
      resetPlayback();
      return;
    }
    currentStepIndex += 1;
    renderAnimationStep(currentStepIndex);
  }, Number(speedControl.value));
}

function prepareAnimation(data) {
  animationSteps = Array.isArray(data.animation_steps) ? data.animation_steps : [];
  currentStepIndex = 0;
  resetPlayback();

  if (!data.animation_enabled || !animationSteps.length) {
    setAnimationAvailability(false, 'Animation unavailable');
    updateAnimationMeta(null, 0, 0);

    if (data.animation_truncated) {
      currentOperationEl.textContent = 'Animation was truncated by the backend.';
    } else if (data.nodes > 25 || data.effective_edges > 120) {
      currentOperationEl.textContent = 'Animation disabled for larger datasets.';
    } else {
      currentOperationEl.textContent = 'No animation snapshots were returned.';
    }
    return;
  }

  const firstStep = animationSteps[0];
  const edgesForRender = getEdgesForRenderFromSnapshot(data, firstStep);
  const elements = buildElementsFromEdgeList(data, edgesForRender, firstStep.node_states);

  document.getElementById('cy').innerHTML = '';
  buildCytoscape(elements, false);

  setAnimationAvailability(true, data.animation_truncated ? 'Animation truncated' : 'Animation ready');
  renderAnimationStep(0);
}

async function runAlgorithm() {
  const file = fileInput.files[0];
  if (!file) {
    statusEl.textContent = 'Choose a dataset file first.';
    return;
  }

  const formData = new FormData();
  formData.append('file', file);

  statusEl.textContent = 'Running Relabel-to-Front on the transportation network...';
  runButton.disabled = true;
  resetPlayback();
  setAnimationAvailability(false, 'Animation idle');
  updateAnimationMeta(null, 0, 0);

  try {
    const response = await fetch('/run', { method: 'POST', body: formData });
    const data = await response.json();
    if (!response.ok) throw new Error(data.error || 'Unknown server error.');

    latestResult = data;
    updateSummary(data);

    const tooLargeToDraw =
      data.edges.length > MAX_GRAPH_EDGES ||
      data.node_states.length > MAX_GRAPH_NODES;

    if (tooLargeToDraw) {
      showGraphSkippedMessage(data);
      setAnimationAvailability(false, 'Animation skipped');
      currentOperationEl.textContent = 'Dataset too large for browser rendering.';
      stepInfoEl.textContent = 'Step — / —';
    } else {
      if (data.animation_enabled && Array.isArray(data.animation_steps) && data.animation_steps.length) {
        prepareAnimation(data);
      } else {
        drawFinalGraph(data);
        setAnimationAvailability(false, 'Final graph only');
        currentOperationEl.textContent = 'Final state shown. No step-by-step animation for this dataset.';
        stepInfoEl.textContent = 'Step — / —';
      }
    }

    statusEl.textContent =
      `Done. The network can deliver ${data.max_flow} trucks/day from the central warehouse to the retail store.`;
  } catch (error) {
    statusEl.textContent = `Error: ${error.message}`;
  } finally {
    runButton.disabled = false;
  }
}

runButton.addEventListener('click', runAlgorithm);

positiveFlowOnly.addEventListener('change', () => {
  if (!latestResult) return;

  const tooLargeToDraw =
    latestResult.edges.length > MAX_GRAPH_EDGES ||
    latestResult.node_states.length > MAX_GRAPH_NODES;

  if (tooLargeToDraw) {
    showGraphSkippedMessage(latestResult);
    return;
  }

  if (latestResult.animation_enabled && animationSteps.length) {
    prepareAnimation(latestResult);
  } else {
    drawFinalGraph(latestResult);
  }
});

playPauseBtn.addEventListener('click', () => {
  if (!animationSteps.length) return;
  if (isPlaying) {
    resetPlayback();
  } else {
    playAnimation();
  }
});

nextStepBtn.addEventListener('click', () => {
  if (!animationSteps.length || !cy) return;
  resetPlayback();
  if (currentStepIndex < animationSteps.length - 1) {
    currentStepIndex += 1;
    renderAnimationStep(currentStepIndex);
  }
});

prevStepBtn.addEventListener('click', () => {
  if (!animationSteps.length || !cy) return;
  resetPlayback();
  if (currentStepIndex > 0) {
    currentStepIndex -= 1;
    renderAnimationStep(currentStepIndex);
  }
});

speedControl.addEventListener('input', () => {
  if (isPlaying) {
    playAnimation();
  }
});

setAnimationAvailability(false, 'Animation idle');