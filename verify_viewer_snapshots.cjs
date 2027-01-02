const { execFileSync } = require('child_process');
const fs = require('fs');
const args = process.argv.slice(2);
const update = args.includes('--update');
const updateUsecase = args.includes('--update-usecase');
const updateTreemap = args.includes('--update-treemap');
const useActual = args.includes('--use-actual');
const selfTest = args.includes('--self-test');
const viewer = args.find(a => !a.startsWith('--')) || 'build/viewer.exe';
function log(s) { fs.writeSync(1, String(s) + '\n'); }
function run(cmd, cmdArgs) {
  const outPath = 'build/_viewer_run_out.tmp';
  const errPath = 'build/_viewer_run_err.tmp';
  const fo = fs.openSync(outPath, 'w');
  const fe = fs.openSync(errPath, 'w');
  let err = null;
  try {
    execFileSync(cmd, cmdArgs, { timeout: 120000, stdio: ['ignore', fo, fe], windowsHide: true });
  } catch (e) {
    err = e;
  } finally {
    fs.closeSync(fo);
    fs.closeSync(fe);
  }
  if (err) {
    const stderr = fs.readFileSync(errPath, 'utf8');
    if (stderr) fs.writeSync(2, stderr);
    throw new Error(cmd + ' ' + cmdArgs.join(' ') + ' status ' + (err.status === undefined ? err.signal : err.status));
  }
  return fs.readFileSync(outPath);
}
function norm(buf) {
  const cr = String.fromCharCode(13);
  const nl = String.fromCharCode(10);
  const bs = String.fromCharCode(92);
  const sl = String.fromCharCode(47);
  const text = buf.toString('utf8').split(cr).join('');
  const lines = text.split(nl);
  for (let i = 0; i < lines.length; i++) {
    const l = lines[i];
    if (/^\[[^\]]* block \d+\] status=/.test(l)) {
      const j = l.indexOf(']');
      if (j > 0) {
        lines[i] = '[' + l.slice(1, j).split(bs).join(sl) + l.slice(j);
      }
    }
  }
  return lines.join(nl);
}
function countBlocks(text) {
  const nl = String.fromCharCode(10);
  return text.split(nl).filter(line => line.startsWith('[') && line.indexOf(' block ') >= 0 && line.indexOf(' status=') >= 0).length;
}
function cmp(actual, expected, label) {
  const nl = String.fromCharCode(10);
  const a = norm(actual);
  const e = norm(expected);
  if (a === e) { log('OK ' + label); return true; }
  const al = a.split(nl);
  const el = e.split(nl);
  const n = Math.min(al.length, el.length);
  for (let i = 0; i < n; i++) {
    if (al[i] !== el[i]) {
      log('DIFF ' + label + ' line ' + (i + 1));
      log('actual: ' + al[i].slice(0, 300));
      log('expected: ' + el[i].slice(0, 300));
      return false;
    }
  }
  log('DIFF length ' + label + ' ' + al.length + ' ' + el.length);
  return false;
}
if (selfTest) {
  const bs = String.fromCharCode(92);
  const sl = String.fromCharCode(47);
  const headerActual = '[tests' + bs + 'class.md block 1] status=OK';
  const headerExpected = '[tests' + sl + 'class.md block 1] status=OK';
  if (!cmp(headerActual, headerExpected, 'selftest-header')) { log('SELFTEST_FAIL header'); process.exit(1); }
  const labelActual = '[A' + bs + 'B]';
  const labelExpected = '[A' + sl + 'B]';
  if (cmp(labelActual, labelExpected, 'selftest-label')) { log('SELFTEST_FAIL label same'); process.exit(1); }
  log('SELFTEST_OK');
  process.exit(0);
}
if (!useActual && !fs.existsSync(viewer)) { log('viewer not found: ' + viewer); process.exit(1); }
const newFiles = ['tests/class.md', 'tests/entityRelationship.md'];
const existingFiles = [
  'tests/flowchart.md',
  'tests/flowchart2.md',
  'tests/flowchart3.md',
  'tests/flowchart4.md',
  'tests/flowchart5.md',
  'tests/flowchart_all.md',
  'tests/flowchart_bad_cases.md',
  'tests/flowchart_v13.md',
  'tests/gantt.md',
  'tests/pie_and_xy_chart.md',
  'tests/sequence.md',
  'tests/stateDiagram.md'
];
let classOut;
if (useActual) {
  classOut = fs.readFileSync('build/viewer_class_er_actual.txt');
} else {
  classOut = run(viewer, newFiles);
  fs.writeFileSync('build/viewer_class_er_actual.txt', classOut);
}
const newCount = countBlocks(norm(classOut));
const expectedNewPath = 'tests/expected_viewer_class_er.txt';
if (update) {
  fs.writeFileSync(expectedNewPath, norm(classOut));
  log('UPDATED ' + expectedNewPath + ' blocks ' + newCount);
} else {
  const expectedNew = fs.readFileSync(expectedNewPath);
  const expectedNewCount = countBlocks(norm(expectedNew));
  log('COUNT new ' + newCount + ' expected ' + expectedNewCount);
  if (newCount !== 54 || expectedNewCount !== 54) {
    log('COUNT_FAIL new ' + newCount + ' ' + expectedNewCount);
    process.exitCode = 1;
  }
  if (!cmp(classOut, expectedNew, 'class_er')) process.exitCode = 1;
}
const usecaseFiles = ['tests/usecase.md'];
let usecaseOut;
if (useActual) {
  usecaseOut = fs.readFileSync('build/viewer_usecase_actual.txt');
} else {
  usecaseOut = run(viewer, usecaseFiles);
  fs.writeFileSync('build/viewer_usecase_actual.txt', usecaseOut);
}
const usecaseCount = countBlocks(norm(usecaseOut));
const expectedUsecasePath = 'tests/expected_viewer_usecase.txt';
if (updateUsecase) {
  fs.writeFileSync(expectedUsecasePath, norm(usecaseOut));
  log('UPDATED ' + expectedUsecasePath + ' blocks ' + usecaseCount);
} else {
  const expectedUsecase = fs.readFileSync(expectedUsecasePath);
  const expectedUsecaseCount = countBlocks(norm(expectedUsecase));
  log('COUNT usecase ' + usecaseCount + ' expected ' + expectedUsecaseCount);
  if (usecaseCount !== 22 || expectedUsecaseCount !== 22) {
    log('COUNT_FAIL usecase ' + usecaseCount + ' ' + expectedUsecaseCount);
    process.exitCode = 1;
  }
  if (!cmp(usecaseOut, expectedUsecase, 'usecase')) process.exitCode = 1;
}


const treeFiles = ['tests/treemap_treeview.md'];
let treeOut;
if (useActual) {
  treeOut = fs.readFileSync('build/viewer_treemap_treeview_actual.txt');
} else {
  treeOut = run(viewer, treeFiles);
  fs.writeFileSync('build/viewer_treemap_treeview_actual.txt', treeOut);
}
const treeCount = countBlocks(norm(treeOut));
const expectedTreePath = 'tests/expected_viewer_treemap_treeview.txt';
if (updateTreemap) {
  fs.writeFileSync(expectedTreePath, norm(treeOut));
  log('UPDATED ' + expectedTreePath + ' blocks ' + treeCount);
} else {
  const expectedTree = fs.readFileSync(expectedTreePath);
  const expectedTreeCount = countBlocks(norm(expectedTree));
  log('COUNT treemap_treeview ' + treeCount + ' expected ' + expectedTreeCount);
  if (treeCount !== 21 || expectedTreeCount !== 21) {
    log('COUNT_FAIL treemap_treeview ' + treeCount + ' ' + expectedTreeCount);
    process.exitCode = 1;
  }
  if (!cmp(treeOut, expectedTree, 'treemap_treeview')) process.exitCode = 1;
}

const updateBlockPacket = args.includes('--update-block-packet');
const blockPacketFiles = ['tests/block.md', 'tests/packet.md'];
let blockPacketOut;
if (useActual) {
  blockPacketOut = fs.readFileSync('build/viewer_block_packet_actual.txt');
} else {
  blockPacketOut = run(viewer, blockPacketFiles);
  fs.writeFileSync('build/viewer_block_packet_actual.txt', blockPacketOut);
}
const blockPacketCount = countBlocks(norm(blockPacketOut));
const expectedBlockPacketPath = 'tests/expected_viewer_block_packet.txt';
if (updateBlockPacket) {
  fs.writeFileSync(expectedBlockPacketPath, norm(blockPacketOut));
  log('UPDATED ' + expectedBlockPacketPath + ' blocks ' + blockPacketCount);
} else {
  const expectedBlockPacket = fs.readFileSync(expectedBlockPacketPath);
  const expectedBlockPacketCount = countBlocks(norm(expectedBlockPacket));
  log('COUNT block_packet ' + blockPacketCount + ' expected ' + expectedBlockPacketCount);
  if (blockPacketCount !== 25 || expectedBlockPacketCount !== 25) {
    log('COUNT_FAIL block_packet ' + blockPacketCount + ' ' + expectedBlockPacketCount);
    process.exitCode = 1;
  }
  if (!cmp(blockPacketOut, expectedBlockPacket, 'block_packet')) process.exitCode = 1;
}
const updateRadarVenn = args.includes('--update-radar-venn');
const radarVennFiles = ['tests/radar_venn.md'];
let radarVennOut;
if (useActual) {
  radarVennOut = fs.readFileSync('build/viewer_radar_venn_actual.txt');
} else {
  radarVennOut = run(viewer, radarVennFiles);
  fs.writeFileSync('build/viewer_radar_venn_actual.txt', radarVennOut);
}
const radarVennCount = countBlocks(norm(radarVennOut));
const expectedRadarVennPath = 'tests/expected_viewer_radar_venn.txt';
if (updateRadarVenn) {
  fs.writeFileSync(expectedRadarVennPath, norm(radarVennOut));
  log('UPDATED ' + expectedRadarVennPath + ' blocks ' + radarVennCount);
} else {
  const expectedRadarVenn = fs.readFileSync(expectedRadarVennPath);
  const expectedRadarVennCount = countBlocks(norm(expectedRadarVenn));
  log('COUNT radar_venn ' + radarVennCount + ' expected ' + expectedRadarVennCount);
  if (radarVennCount !== 9 || expectedRadarVennCount !== 9) {
    log('COUNT_FAIL radar_venn ' + radarVennCount + ' ' + expectedRadarVennCount);
    process.exitCode = 1;
  }
  if (!cmp(radarVennOut, expectedRadarVenn, 'radar_venn')) process.exitCode = 1;
}

const updateC4Kanban = args.includes('--update-c4-kanban');
const c4KanbanFiles = ['tests/c4_kanban.md'];
let c4KanbanOut;
if (useActual) {
  c4KanbanOut = fs.readFileSync('build/viewer_c4_kanban_actual.txt');
} else {
  c4KanbanOut = run(viewer, c4KanbanFiles);
  fs.writeFileSync('build/viewer_c4_kanban_actual.txt', c4KanbanOut);
}
const c4KanbanCount = countBlocks(norm(c4KanbanOut));
const expectedC4KanbanPath = 'tests/expected_viewer_c4_kanban.txt';
if (updateC4Kanban) {
  fs.writeFileSync(expectedC4KanbanPath, norm(c4KanbanOut));
  log('UPDATED ' + expectedC4KanbanPath + ' blocks ' + c4KanbanCount);
} else {
  const expectedC4Kanban = fs.readFileSync(expectedC4KanbanPath);
  const expectedC4KanbanCount = countBlocks(norm(expectedC4Kanban));
  const actualOk = norm(c4KanbanOut).split(String.fromCharCode(10)).filter(l => l.startsWith('[') && l.indexOf(' block ') >= 0 && l.indexOf(' status=OK') >= 0).length;
  const expectedOk = norm(expectedC4Kanban).split(String.fromCharCode(10)).filter(l => l.startsWith('[') && l.indexOf(' block ') >= 0 && l.indexOf(' status=OK') >= 0).length;
  log('COUNT c4_kanban ' + c4KanbanCount + ' expected ' + expectedC4KanbanCount + ' ok ' + actualOk + ' ' + expectedOk);
  if (c4KanbanCount !== 8 || expectedC4KanbanCount !== 8 || actualOk !== 8 || expectedOk !== 8) { log('COUNT_FAIL c4_kanban ' + c4KanbanCount + ' ' + expectedC4KanbanCount + ' ' + actualOk + ' ' + expectedOk); process.exitCode = 1; }
  if (!cmp(c4KanbanOut, expectedC4Kanban, 'c4_kanban')) process.exitCode = 1;
  // OK count checked above
}

let existingOut;
if (useActual) {
  existingOut = fs.readFileSync('build/viewer_existing_actual.txt');
} else {
  existingOut = run(viewer, existingFiles);
  fs.writeFileSync('build/viewer_existing_actual.txt', existingOut);
}
const existingCount = countBlocks(norm(existingOut));
const expectedExistingPath = 'tests/expected_viewer_existing258.txt';
const expectedExisting = fs.readFileSync(expectedExistingPath);
const expectedExistingCount = countBlocks(norm(expectedExisting));
log('COUNT existing ' + existingCount + ' expected ' + expectedExistingCount);
if (existingCount !== 258 || expectedExistingCount !== 258) {
  log('COUNT_FAIL existing ' + existingCount + ' ' + expectedExistingCount);
  process.exitCode = 1;
}
if (!cmp(existingOut, expectedExisting, 'existing258')) process.exitCode = 1;
process.exit(process.exitCode || 0);
