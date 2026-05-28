"use strict";

/* ===================================================================
 * chronyw - Web frontend for chrony NTP
 *
 * Communicates with chronyw backend via REST API.
 * API endpoints:
 *   POST /api/exec  cmd=<command>  → { ok, output }
 *   POST /api/csv   cmd=<command>  → { ok, csv }
 * =================================================================== */

/* --- API Layer ----------------------------------------------------------- */

var activeController = null;

function abortPending() {
    if (activeController) {
        activeController.abort();
        activeController = null;
    }
}

async function apiExec(cmd, signal) {
    var opts = {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: "cmd=" + encodeURIComponent(cmd)
    };
    if (signal) opts.signal = signal;
    var resp = await fetch("/api/exec", opts);
    var data = await resp.json();
    if (!data.ok) throw new Error(data.error || "Unknown error");
    return data.output;
}

async function apiCsv(cmd, signal) {
    var opts = {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: "cmd=" + encodeURIComponent(cmd)
    };
    if (signal) opts.signal = signal;
    var resp = await fetch("/api/csv", opts);
    var data = await resp.json();
    if (!data.ok) throw new Error(data.error || "Unknown error");
    return data.csv;
}

/* --- Toast Notifications ------------------------------------------------- */

function showToast(msg, type) {
    type = type || "info";
    var container = document.getElementById("toasts");
    var el = document.createElement("div");
    el.className = "toast toast-" + type;
    el.textContent = msg;
    container.appendChild(el);
    requestAnimationFrame(function() {
        el.classList.add("toast-visible");
    });
    setTimeout(function() {
        el.classList.remove("toast-visible");
        setTimeout(function() { el.remove(); }, 300);
    }, 3000);
}

/* --- Tab Switching -------------------------------------------------------- */

var currentTab = "dashboard";

function switchTab(name) {
    document.querySelectorAll(".sidebar-icon").forEach(function(btn) {
        btn.classList.toggle("active", btn.getAttribute("data-tab") === name);
    });
    document.querySelectorAll(".tab-panel").forEach(function(panel) {
        var isActive = panel.id === "tab-" + name;
        panel.classList.toggle("active", isActive);
        if (panel.id === "tab-terminal" && isActive) {
            panel.style.display = "flex";
        } else if (panel.id === "tab-terminal") {
            panel.style.display = "none";
        }
    });
    currentTab = name;
    refreshCurrentTab();
}

/* --- Modal Helpers -------------------------------------------------------- */

function openModal(id) {
    document.getElementById(id).classList.add("active");
}

function closeModal(id) {
    document.getElementById(id).classList.remove("active");
}

function showAddSourceModal() {
    document.getElementById("add-src-addr").value = "";
    document.getElementById("add-src-opts").value = "";
    openModal("modal-add-source");
}

function confirmAction(cmd, message) {
    document.getElementById("confirm-message").textContent = message;
    document.getElementById("confirm-btn").onclick = function() {
        closeModal("modal-confirm");
        execAction(cmd);
    };
    openModal("modal-confirm");
}

/* --- Formatting Helpers -------------------------------------------------- */

function fmtOffset(seconds) {
    var v = parseFloat(seconds);
    if (isNaN(v)) return seconds;
    var abs = Math.abs(v);
    if (abs < 0.000001) return (v * 1e9).toFixed(1) + " ns";
    if (abs < 0.001) return (v * 1e6).toFixed(1) + " us";
    if (abs < 1) return (v * 1e3).toFixed(3) + " ms";
    return v.toFixed(6) + " s";
}

function fmtFreq(ppm) {
    var v = parseFloat(ppm);
    if (isNaN(v)) return ppm;
    return v.toFixed(3) + " ppm";
}

function fmtInterval(seconds) {
    var v = parseInt(seconds, 10);
    if (isNaN(v)) return seconds;
    if (v < 0) return "-";
    if (v < 60) return v + "s";
    if (v < 3600) return Math.floor(v / 60) + "m " + (v % 60) + "s";
    if (v < 86400) return Math.floor(v / 3600) + "h " + Math.floor((v % 3600) / 60) + "m";
    return Math.floor(v / 86400) + "d " + Math.floor((v % 86400) / 3600) + "h";
}

function fmtReach(octal) {
    var v = parseInt(octal, 8);
    if (isNaN(v)) return octal;
    var bits = "";
    for (var i = 7; i >= 0; i--) bits += (v >> i) & 1 ? "1" : "0";
    return octal + " [" + bits + "]";
}

/* Source state character to CSS class and label */
function stateInfo(ch) {
    switch (ch) {
        case "*": return { cls: "selected",    label: "Current" };
        case "+": return { cls: "combined",    label: "Combined" };
        case "-": return { cls: "excluded",    label: "Not combined" };
        case "?": return { cls: "unreachable", label: "Unreachable" };
        case "x": return { cls: "falseticker", label: "Falseticker" };
        case "~": return { cls: "jittery",     label: "Jittery" };
        default:  return { cls: "",            label: ch };
    }
}

function modeLabel(ch) {
    switch (ch) {
        case "^": return "Server";
        case "=": return "Peer";
        case "#": return "RefClk";
        default:  return ch;
    }
}

function escHtml(s) {
    var d = document.createElement("div");
    d.textContent = s;
    return d.innerHTML;
}

/* --- Dashboard ----------------------------------------------------------- */

async function refreshDashboard(signal) {
    try {
        var text = await apiExec("tracking", signal);
        updateStatus(true);

        var lines = text.split("\n");
        var info = {};
        lines.forEach(function(line) {
            var m = line.match(/^(.+?)\s*:\s*(.+)$/);
            if (m) info[m[1].trim()] = m[2].trim();
        });

        document.getElementById("m-stratum").textContent = info["Stratum"] || "--";
        document.getElementById("m-offset").textContent =
            fmtOffset(parseFloat((info["System time"] || "0").split(" ")[0]));
        document.getElementById("m-rootdelay").textContent =
            fmtOffset(parseFloat((info["Root delay"] || "0").split(" ")[0]));
        document.getElementById("m-freq").textContent =
            fmtFreq(parseFloat((info["Frequency"] || "0").split(" ")[0]));

        var leap = info["Leap status"] || "Unknown";
        var badge = document.getElementById("dash-leap-badge");
        badge.textContent = leap;
        badge.className = "chrony-status-badge";
        if (leap === "Normal") badge.classList.add("ok");
        else if (leap === "Not synchronised") badge.classList.add("error");
        else badge.classList.add("warn");

        var tbody = document.querySelector("#tracking-table tbody");
        tbody.innerHTML = "";
        var trackingKeys = [
            "Reference ID", "Stratum", "Ref time (UTC)", "System time",
            "Last offset", "RMS offset", "Frequency", "Residual freq",
            "Skew", "Root delay", "Root dispersion", "Update interval", "Leap status"
        ];
        trackingKeys.forEach(function(key) {
            if (!info[key]) return;
            var tr = document.createElement("tr");
            tr.innerHTML = "<td style='color:var(--text-dim);font-family:var(--font);width:160px;'>" +
                escHtml(key) + "</td><td>" + escHtml(info[key]) + "</td>";
            tbody.appendChild(tr);
        });
    } catch (e) {
        if (e.name === "AbortError") return;
        updateStatus(false);
    }

    try {
        var actText = await apiExec("activity", signal);
        var grid = document.getElementById("activity-grid");
        grid.innerHTML = "";
        var actLines = actText.trim().split("\n");
        actLines.forEach(function(line) {
            line = line.trim();
            if (!line) return;
            if (line.match(/^\d+ OK$/)) return;
            var m = line.match(/^(\d+)\s+(.+)$/);
            if (m) {
                var item = document.createElement("div");
                item.className = "chrony-overview-item";
                item.innerHTML = '<div class="chrony-overview-label">' + escHtml(m[2]) + '</div>' +
                    '<div class="chrony-overview-value">' + escHtml(m[1]) + '</div>';
                grid.appendChild(item);
            }
        });
    } catch (e) {
        if (e.name === "AbortError") return;
    }

    try {
        var smoothText = await apiExec("smoothing", signal);
        document.getElementById("smoothing-body").innerHTML =
            '<pre class="log-output">' + escHtml(smoothText) + '</pre>';
    } catch (e) { /* ignore */ }
}

/* --- Sources ------------------------------------------------------------- */

var selectedSource = null;

async function refreshSources(signal) {
    try {
        var text = await apiExec("sources -v", signal);
        updateStatus(true);

        var tbody = document.getElementById("sources-tbody");
        tbody.innerHTML = "";

        var lines = text.split("\n");
        var dataStarted = false;
        var count = 0;

        lines.forEach(function(line) {
            if (line.match(/^={2,}/)) { dataStarted = true; return; }
            if (!dataStarted) return;
            if (!line.trim()) return;
            if (line.length < 4) return;

            var mode = line[0];
            var state = line[1];
            if ("^=#".indexOf(mode) < 0) return;

            count++;
            var parts = line.substring(3).trim().split(/\s+/);
            if (parts.length < 7) return;

            var name = parts[0];
            var stratum = parts[1];
            var poll = parts[2];
            var reach = parts[3];
            var lastRx = parts[4];

            var rest = parts.slice(5).join(" ");
            var offsetMatch = rest.match(/([+-]?\d+\S*)\[([+-]?\d+\S*)\]\s*\+\/\-\s*(\S+)/);
            var adjOffset = offsetMatch ? offsetMatch[1] : "-";
            var errEst = offsetMatch ? offsetMatch[3] : "-";

            var si = stateInfo(state);
            var tr = document.createElement("tr");
            if (name === selectedSource) tr.classList.add("selected");
            tr.setAttribute("data-source", name);
            tr.onclick = function() { selectSource(name); };

            tr.innerHTML =
                "<td>" + escHtml(modeLabel(mode)) + "</td>" +
                '<td><span class="chrony-source-status ' + si.cls + '">' +
                    '<span class="dot"></span> ' + escHtml(si.label) + '</span></td>' +
                "<td>" + escHtml(name) + "</td>" +
                "<td>" + escHtml(stratum) + "</td>" +
                "<td>" + escHtml(poll) + "</td>" +
                "<td>" + escHtml(reach) + "</td>" +
                "<td>" + escHtml(lastRx) + "</td>" +
                "<td>" + escHtml(adjOffset) + "</td>" +
                "<td>" + escHtml(errEst) + "</td>";
            tbody.appendChild(tr);
        });

        document.getElementById("sources-count").textContent = count;
    } catch (e) {
        if (e.name === "AbortError") return;
        updateStatus(false);
    }

    try {
        var selText = await apiExec("selectdata -v", signal);
        document.getElementById("selectdata-output").textContent = selText;
    } catch (e) {
        if (e.name === "AbortError") return;
    }
}

async function selectSource(name) {
    selectedSource = name;
    document.querySelectorAll("#sources-tbody tr").forEach(function(tr) {
        tr.classList.toggle("selected", tr.getAttribute("data-source") === name);
    });

    var card = document.getElementById("ntpdata-card");
    card.style.display = "block";
    document.getElementById("ntpdata-name").textContent = name;

    try {
        var text = await apiExec("ntpdata " + name);
        document.getElementById("ntpdata-output").textContent = text;
    } catch (e) {
        document.getElementById("ntpdata-output").textContent = "Error: " + e.message;
    }
}

/* --- Statistics ---------------------------------------------------------- */

async function refreshStats(signal) {
    try {
        var text = await apiExec("sourcestats -v", signal);
        updateStatus(true);

        var tbody = document.getElementById("sourcestats-tbody");
        tbody.innerHTML = "";

        var lines = text.split("\n");
        var dataStarted = false;

        lines.forEach(function(line) {
            if (line.match(/^={2,}/)) { dataStarted = true; return; }
            if (!dataStarted) return;
            if (!line.trim()) return;

            var parts = line.trim().split(/\s+/);
            if (parts.length < 8) return;

            var tr = document.createElement("tr");
            tr.innerHTML =
                "<td>" + escHtml(parts[0]) + "</td>" +
                "<td>" + escHtml(parts[1]) + "</td>" +
                "<td>" + escHtml(parts[2]) + "</td>" +
                "<td>" + escHtml(parts[3]) + "</td>" +
                "<td>" + escHtml(parts[4] + " " + (parts[5] || "")) + "</td>" +
                "<td>" + escHtml(parts[6] || "") + "</td>" +
                "<td>" + escHtml(parts[7] || "") + "</td>" +
                "<td>" + escHtml(parts[8] || "") + "</td>";
            tbody.appendChild(tr);
        });
    } catch (e) {
        if (e.name === "AbortError") return;
        updateStatus(false);
    }

    try {
        var ssText = await apiExec("serverstats", signal);
        document.getElementById("serverstats-output").textContent = ssText;
    } catch (e) {
        if (e.name === "AbortError") return;
    }

    try {
        var adText = await apiExec("authdata -v", signal);
        document.getElementById("authdata-output").textContent = adText;
    } catch (e) {
        if (e.name === "AbortError") return;
    }

    try {
        var rtcText = await apiExec("rtcdata", signal);
        document.getElementById("rtcdata-output").textContent = rtcText;
    } catch (e) { /* ignore */ }
}

/* --- Clients ------------------------------------------------------------- */

async function refreshClients(signal) {
    try {
        var text = await apiExec("clients", signal);
        updateStatus(true);

        var tbody = document.getElementById("clients-tbody");
        tbody.innerHTML = "";

        var lines = text.split("\n");
        var dataStarted = false;

        lines.forEach(function(line) {
            if (line.match(/^={2,}/)) { dataStarted = true; return; }
            if (!dataStarted) return;
            if (!line.trim()) return;

            var parts = line.trim().split(/\s+/);
            if (parts.length < 10) return;

            var tr = document.createElement("tr");
            for (var i = 0; i < 10 && i < parts.length; i++) {
                var td = document.createElement("td");
                td.textContent = parts[i];
                tr.appendChild(td);
            }
            tbody.appendChild(tr);
        });
    } catch (e) {
        if (e.name === "AbortError") return;
        updateStatus(false);
    }
}

/* --- Access Control ------------------------------------------------------ */

async function applyAcl(type) {
    var action, subnet, resultId;
    if (type === "ntp") {
        action = document.getElementById("ntp-acl-action").value;
        subnet = document.getElementById("ntp-acl-subnet").value.trim();
        resultId = "ntp-acl-result";
    } else {
        action = document.getElementById("cmd-acl-action").value;
        subnet = document.getElementById("cmd-acl-subnet").value.trim();
        resultId = "cmd-acl-result";
    }

    var cmd = action;
    if (subnet) cmd += " " + subnet;

    try {
        var result = await apiExec(cmd);
        document.getElementById(resultId).textContent = result;
        showToast("ACL applied", "success");
    } catch (e) {
        document.getElementById(resultId).textContent = "Error: " + e.message;
        showToast("ACL failed: " + e.message, "error");
    }
}

async function checkAccess(type) {
    var addr, resultId, cmdPrefix;
    if (type === "ntp") {
        addr = document.getElementById("ntp-accheck-addr").value.trim();
        resultId = "ntp-acl-result";
        cmdPrefix = "accheck";
    } else {
        addr = document.getElementById("cmd-accheck-addr").value.trim();
        resultId = "cmd-acl-result";
        cmdPrefix = "cmdaccheck";
    }

    if (!addr) { showToast("Enter an address", "warning"); return; }

    try {
        var result = await apiExec(cmdPrefix + " " + addr);
        document.getElementById(resultId).textContent = result;
    } catch (e) {
        document.getElementById(resultId).textContent = "Error: " + e.message;
    }
}

/* --- Admin Actions ------------------------------------------------------- */

async function execAction(cmd) {
    try {
        var result = await apiExec(cmd);
        var resultEl = document.getElementById("admin-result");
        if (resultEl) resultEl.textContent = result;
        showToast(cmd + ": OK", "success");
        return result;
    } catch (e) {
        showToast(cmd + ": " + e.message, "error");
        return null;
    }
}

async function addSource() {
    var type = document.getElementById("add-src-type").value;
    var addr = document.getElementById("add-src-addr").value.trim();
    var opts = document.getElementById("add-src-opts").value.trim();

    if (!addr) { showToast("Enter an address", "warning"); return; }

    var cmd = "add " + type + " " + addr;
    if (opts) cmd += " " + opts;

    try {
        var result = await apiExec(cmd);
        closeModal("modal-add-source");
        showToast("Source added", "success");
        refreshSources();
    } catch (e) {
        showToast("Failed: " + e.message, "error");
    }
}

async function deleteSource() {
    var addr = document.getElementById("del-src-addr").value.trim();
    if (!addr) { showToast("Enter an address", "warning"); return; }

    try {
        await apiExec("delete " + addr);
        closeModal("modal-delete-source");
        showToast("Source deleted", "success");
        refreshSources();
    } catch (e) {
        showToast("Failed: " + e.message, "error");
    }
}

async function setSourceParam() {
    var addr = document.getElementById("param-addr").value.trim();
    var param = document.getElementById("param-name").value;
    var val = document.getElementById("param-value").value.trim();

    if (!addr || !val) { showToast("Enter address and value", "warning"); return; }
    await execAction(param + " " + addr + " " + val);
}

async function setSelectOpts() {
    var addr = document.getElementById("selectopts-addr").value.trim();
    var opts = document.getElementById("selectopts-opts").value.trim();
    if (!addr || !opts) { showToast("Enter address and options", "warning"); return; }
    await execAction("selectopts " + addr + " " + opts);
}

async function setManualTime() {
    var time = document.getElementById("manual-time").value.trim();
    if (!time) { showToast("Enter a time value", "warning"); return; }
    try {
        var result = await apiExec("settime " + time);
        document.getElementById("manual-output").textContent = result;
        showToast("Time set", "success");
    } catch (e) {
        document.getElementById("manual-output").textContent = "Error: " + e.message;
    }
}

async function deleteManualEntry() {
    var idx = document.getElementById("manual-del-idx").value;
    if (idx === "") { showToast("Enter index", "warning"); return; }
    try {
        var result = await apiExec("manual delete " + idx);
        document.getElementById("manual-output").textContent = result;
        showToast("Entry deleted", "success");
    } catch (e) {
        document.getElementById("manual-output").textContent = "Error: " + e.message;
    }
}

async function refreshManualList() {
    try {
        var result = await apiExec("manual list");
        document.getElementById("manual-output").textContent = result;
    } catch (e) {
        document.getElementById("manual-output").textContent = "Error: " + e.message;
    }
}

async function setLocal() {
    var stratum = document.getElementById("local-stratum").value || "10";
    await execAction("local stratum " + stratum);
}

async function doBurst() {
    var good = document.getElementById("burst-good").value || "5";
    var max = document.getElementById("burst-max").value || "10";
    var addr = document.getElementById("burst-addr").value.trim();
    var cmd = "burst " + good + "/" + max;
    if (addr) cmd += " " + addr;
    await execAction(cmd);
}

async function setReselectDist() {
    var val = document.getElementById("reselectdist-val").value.trim();
    if (!val) { showToast("Enter a value", "warning"); return; }
    await execAction("reselectdist " + val);
}

/* --- Terminal ------------------------------------------------------------ */

var terminalHistory = [];
var historyIndex = -1;

function terminalExec() {
    var input = document.getElementById("terminal-input");
    var cmd = input.value.trim();
    if (!cmd) return;

    terminalHistory.push(cmd);
    historyIndex = terminalHistory.length;

    var output = document.getElementById("terminal-output");
    output.textContent += "chronyc> " + cmd + "\n";
    input.value = "";

    apiExec(cmd).then(function(result) {
        output.textContent += result + "\n";
        output.scrollTop = output.scrollHeight;
    }).catch(function(e) {
        output.textContent += "Error: " + e.message + "\n";
        output.scrollTop = output.scrollHeight;
    });
}

function clearTerminal() {
    document.getElementById("terminal-output").textContent = "";
}

/* --- Status --------------------------------------------------------------- */

function updateStatus(connected) {
    var dot = document.getElementById("status-dot");
    var text = document.getElementById("status-text");
    if (connected) {
        dot.className = "status-dot connected";
        text.textContent = "Connected";
    } else {
        dot.className = "status-dot disconnected";
        text.textContent = "Connection error";
    }
}

function updateClock() {
    var now = new Date();
    document.getElementById("status-time").textContent =
        now.toLocaleTimeString();
}

/* --- Auto Refresh -------------------------------------------------------- */

var refreshTimer = null;
var isRefreshing = false;

function refreshCurrentTab() {
    abortPending();
    activeController = new AbortController();
    var signal = activeController.signal;

    switch (currentTab) {
        case "dashboard": return refreshDashboard(signal);
        case "sources":   return refreshSources(signal);
        case "stats":     return refreshStats(signal);
        case "clients":   return refreshClients(signal);
        default:          return Promise.resolve();
    }
}

function scheduleNextRefresh() {
    if (refreshTimer) clearTimeout(refreshTimer);
    refreshTimer = setTimeout(function() {
        if (!document.getElementById("auto-refresh-cb").checked) {
            scheduleNextRefresh();
            return;
        }
        if (isRefreshing) return;
        isRefreshing = true;
        refreshCurrentTab().catch(function() {}).finally(function() {
            isRefreshing = false;
            scheduleNextRefresh();
        });
    }, 5000);
}

function startAutoRefresh() {
    stopAutoRefresh();
    scheduleNextRefresh();
}

function stopAutoRefresh() {
    if (refreshTimer) {
        clearTimeout(refreshTimer);
        refreshTimer = null;
    }
}

/* --- Initialization ------------------------------------------------------ */

document.addEventListener("DOMContentLoaded", function() {
    /* Sidebar tab switching */
    document.querySelectorAll(".sidebar-icon").forEach(function(btn) {
        btn.addEventListener("click", function() {
            var tab = btn.getAttribute("data-tab");
            if (tab) switchTab(tab);
        });
    });

    /* Terminal input: Enter key and history */
    var termInput = document.getElementById("terminal-input");
    termInput.addEventListener("keydown", function(e) {
        if (e.key === "Enter") {
            e.preventDefault();
            terminalExec();
        } else if (e.key === "ArrowUp") {
            e.preventDefault();
            if (historyIndex > 0) {
                historyIndex--;
                termInput.value = terminalHistory[historyIndex];
            }
        } else if (e.key === "ArrowDown") {
            e.preventDefault();
            if (historyIndex < terminalHistory.length - 1) {
                historyIndex++;
                termInput.value = terminalHistory[historyIndex];
            } else {
                historyIndex = terminalHistory.length;
                termInput.value = "";
            }
        }
    });

    /* Clock update */
    updateClock();
    setInterval(updateClock, 1000);

    /* Initial data load */
    refreshDashboard();
    startAutoRefresh();
});
