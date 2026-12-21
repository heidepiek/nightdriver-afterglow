import { useState, useEffect, useContext } from 'react';
import { IconButton, Icon, Typography, Box, TextField, InputAdornment } from '@mui/material';
import { Dialog, DialogActions, DialogContent, DialogTitle, Button, Checkbox, FormControlLabel } from "@mui/material";
import { statsStyle } from './style';
import httpPrefix from '../../../espaddr';
import StaticStatsPanel from './static/static';
import AreaStat from './areachart/areachart';
import BarStat from './barchart/barchart';
import PropTypes from 'prop-types';
import { StatsContext } from '../../../context/statsContext';

const formatBytes = (bytes) => {
    if (bytes === undefined || bytes === null || Number.isNaN(bytes)) {
        return '—';
    }
    if (bytes >= 1024 * 1024) {
        return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
    }
    if (bytes >= 1024) {
        return `${(bytes / 1024).toFixed(1)} KB`;
    }
    return `${bytes} B`;
};

const formatPercent = (value) => {
    if (value === undefined || value === null || Number.isNaN(value)) {
        return '—';
    }
    return `${Number(value).toFixed(1)}%`;
};

const formatFps = (value) => {
    if (value === undefined || value === null || Number.isNaN(value)) {
        return '—';
    }
    return `${Number(value).toFixed(1)} fps`;
};

const StatsSettingsDialog = ({ statsRefreshRate, setStatsRefreshRate, maxSamples, setMaxSamples, animateChart, setAnimateChart, open, setOpen }) => {
    return (
        <Dialog open={open} onClose={() => setOpen(false)}>
            <DialogTitle>Statistics Configuration</DialogTitle>
            <DialogContent>
                <TextField
                    value={statsRefreshRate}
                    label="Refresh Rate"
                    InputProps={{
                        endAdornment: <InputAdornment position="end">Sec</InputAdornment>,
                        inputProps: { min: 1, max: 60 }
                    }}
                    type="number"
                    id='refresh-rate'
                    onChange={e => {
                        const raw = Number(e.target.value);
                        const v = raw < 1 ? 1 : raw > 60 ? 60 : raw;
                        setStatsRefreshRate(v);
                    }}
                    margin="dense"
                    fullWidth={true}
                    variant="standard"
                />
                <TextField
                    value={maxSamples}
                    type="number"
                    label="Max Samples"
                    id='max-samples'
                    InputProps={{
                        endAdornment: <InputAdornment position="end">Samples</InputAdornment>,
                        inputProps: { min: 3, max: 250 }
                    }}
                    onChange={e => {
                        const raw = Number(e.target.value);
                        const v = raw < 3 ? 3 : raw > 250 ? 250 : raw;
                        setMaxSamples(v);
                    }}
                    margin="dense"
                    fullWidth={true}
                    variant="standard"
                />
                <FormControlLabel
                    label="Animate Chart"
                    control={
                        <Checkbox
                            checked={animateChart}
                            onChange={(e) => setAnimateChart(e.target.checked)}
                        />
                    }
                />
            </DialogContent>
            <DialogActions>
                <Button onClick={() => setOpen(false)}>Done</Button>
            </DialogActions>
        </Dialog>
    );
};

const StatsPanel = ({ open, addNotification }) => {
    const config = JSON.parse(localStorage.getItem('statsConfig'));
    const [statistics, setStatistics] = useState(undefined);
    const [timer, setTimer] = useState(undefined);
    const [lastRefreshDate, setLastRefreshDate] = useState(undefined);
    const [abortControler, setAbortControler] = useState(undefined);
    const [statsRefreshRate, setStatsRefreshRate] = useState(config && config.statsRefreshRate !== undefined ? config.statsRefreshRate : 3);
    const [maxSamples, setMaxSamples] = useState(config && config.maxSamples !== undefined ? config.maxSamples : 50);
    const [animateChart, setAnimateChart] = useState(config && config.animateChart !== undefined ? config.animateChart : false);
    const [openedCategories, setOpenedCategories] = useState({
        CPU: false,
        FPS: false,
        Memory: false,
        Device: false
    });
    const [settingsOpen, setSettingsOpen] = useState(false);

    const {
        appPartition,
        appSha256,
        gitVersion,
        heapSize,
        dmaSize,
        psRamSize,
        chipCores,
        chipModel,
        chipSpeed,
        codeSize,
        codeFree,
        flashSize
    } = useContext(StatsContext);

    useEffect(() => {
        localStorage.setItem('statsConfig', JSON.stringify({
            statsRefreshRate,
            animateChart,
            maxSamples
        }));
    }, [statsRefreshRate, animateChart, maxSamples]);

    const getStats = (aborter) => fetch(`${httpPrefix !== undefined ? httpPrefix : ""}/statistics/dynamic`, { signal: aborter.signal })
        .then(resp => resp.json())
        .then(stats => {
            setAbortControler(undefined);

            const cpuStat = { "Core 0": stats.CPU_USED_CORE0 };
            if (chipCores > 1) {
                cpuStat["Core 1"] = stats.CPU_USED_CORE1;
            }

            const memory = {
                "Heap (DRAM)": {
                    stat: {
                        Used: Math.max(0, heapSize - stats.HEAP_FREE),
                        Free: stats.HEAP_FREE,
                        "Min Free": stats.HEAP_MIN,
                        Total: heapSize
                    },
                    idleField: "Free",
                    headerFields: ["Total", "Min Free"],
                    ignored: ["Total", "Min Free"],
                    formatValue: formatBytes
                },
                "DMA Heap": {
                    stat: {
                        Used: Math.max(0, dmaSize - stats.DMA_FREE),
                        Free: stats.DMA_FREE,
                        "Largest Block": stats.DMA_MIN,
                        Total: dmaSize
                    },
                    idleField: "Free",
                    headerFields: ["Total", "Largest Block"],
                    ignored: ["Total", "Largest Block"],
                    formatValue: formatBytes
                }
            };

            if (psRamSize > 0) {
                memory["PSRAM"] = {
                    stat: {
                        Used: Math.max(0, psRamSize - stats.PSRAM_FREE),
                        Free: stats.PSRAM_FREE,
                        "Min Free": stats.PSRAM_MIN,
                        Total: psRamSize
                    },
                    idleField: "Free",
                    headerFields: ["Total", "Min Free"],
                    ignored: ["Total", "Min Free"],
                    formatValue: formatBytes
                };
            }

            const shortSha = appSha256 ? appSha256.slice(0, 12) : '';

            return {
                CPU: {
                    "CPU Usage": {
                        stat: cpuStat,
                        chartMode: "lines",
                        yDomain: [0, 100],
                        formatValue: formatPercent
                    }
                },
                FPS: {
                    "Frame Rates": {
                        stat: {
                            LED: stats.LED_FPS,
                            Serial: stats.SERIAL_FPS,
                            Audio: stats.AUDIO_FPS
                        },
                        chartMode: "lines",
                        formatValue: formatFps
                    }
                },
                Memory: memory,
                Device: {
                    Chip: {
                        stat: {
                            Model: chipModel,
                            Cores: chipCores,
                            Clock: `${chipSpeed} MHz`
                        },
                        static: true,
                        headerFields: ["Model", "Clock"]
                    },
                    Firmware: {
                        stat: {
                            Version: gitVersion,
                            Partition: appPartition,
                            "ELF SHA-256": shortSha && appSha256 !== shortSha ? `${shortSha}...` : appSha256,
                            ...(codeSize > 0 ? { "Sketch Size": formatBytes(codeSize) } : {})
                        },
                        static: true,
                        headerFields: ["Version", "Partition"]
                    },
                    Flash: {
                        stat: {
                            ...(codeSize > 0 ? { Used: formatBytes(codeSize) } : {}),
                            ...(codeFree > 0 ? { Free: formatBytes(codeFree) } : {}),
                            "Total Flash": formatBytes(flashSize)
                        },
                        static: true,
                        headerFields: codeSize > 0 ? ["Used", "Total Flash"] : ["Total Flash"]
                    }
                }
            };
        });

    useEffect(() => {
        if (abortControler) {
            abortControler.abort();
        }

        if (open) {
            const aborter = new AbortController();
            setAbortControler(aborter);

            getStats(aborter)
                .then(setStatistics)
                .catch(err => {
                    if (err?.name !== 'AbortError') {
                        addNotification("Error", "Service", "Get Statistics", err);
                    }
                });

            if (timer) {
                clearTimeout(timer);
                setTimer(undefined);
            }

            if (statsRefreshRate && open) {
                setTimer(setTimeout(() => setLastRefreshDate(Date.now()), statsRefreshRate * 1000));
            }

            return () => {
                timer && clearTimeout(timer);
                abortControler && abortControler.abort();
            };
        }
    }, [statsRefreshRate, lastRefreshDate, open, chipCores, appPartition, appSha256, gitVersion]);

    if (!statistics && open) {
        return <Box>Loading...</Box>;
    }

    const toggleCategory = (catKey) => {
        setOpenedCategories(prev => ({ ...prev, [catKey]: !prev[catKey] }));
    };

    const renderChartCard = (catKey, entryName, entry) => {
        const isOpen = openedCategories[catKey];
        return (
            <Box
                key={`${catKey}-${entryName}`}
                onClick={() => toggleCategory(catKey)}
                sx={statsStyle.card}>
                {entry.idleField && (
                    <BarStat
                        key={`Bar-${entryName}`}
                        name={entryName}
                        category={catKey}
                        detail={isOpen}
                        rawvalue={entry.stat}
                        idleField={entry.idleField}
                        statsAnimateChange={animateChart}
                        headerFields={entry.headerFields}
                        ignored={entry.ignored || []} />
                )}
                <AreaStat
                    key={`Area-${entryName}`}
                    name={entryName}
                    category={catKey}
                    detail={isOpen}
                    statsAnimateChange={animateChart}
                    rawvalue={entry.stat}
                    maxSamples={maxSamples}
                    idleField={entry.idleField}
                    headerFields={entry.headerFields}
                    ignored={entry.ignored || []}
                    chartMode={entry.chartMode || (entry.idleField ? "stackedPercent" : "lines")}
                    yDomain={entry.yDomain}
                    formatValue={entry.formatValue} />
            </Box>
        );
    };

    const hidden = open ? {} : statsStyle.hidden;
    const memoryEntries = statistics ? Object.entries(statistics.Memory) : [];

    return statistics && (
        <Box sx={{ ...statsStyle.root, ...hidden }}>
            <Box sx={statsStyle.toolbar}>
                <Typography variant="subtitle1" color="textPrimary">System Statistics</Typography>
                <IconButton size="small" onClick={() => setSettingsOpen(true)} title="Statistics settings">
                    <Icon>settings</Icon>
                </IconButton>
            </Box>

            {settingsOpen && (
                <StatsSettingsDialog
                    statsRefreshRate={statsRefreshRate}
                    setStatsRefreshRate={setStatsRefreshRate}
                    maxSamples={maxSamples}
                    setMaxSamples={setMaxSamples}
                    animateChart={animateChart}
                    setAnimateChart={setAnimateChart}
                    open={settingsOpen}
                    setOpen={setSettingsOpen}
                />
            )}

            <Box sx={statsStyle.topGrid}>
                <Box sx={statsStyle.section}>
                    <Box sx={statsStyle.sectionHeader}>
                        <Typography variant="subtitle2" color="textPrimary">CPU</Typography>
                        {openedCategories.CPU && (
                            <IconButton size="small" onClick={() => toggleCategory("CPU")}>
                                <Icon fontSize="small">minimize</Icon>
                            </IconButton>
                        )}
                    </Box>
                    {Object.entries(statistics.CPU).map(([name, entry]) => renderChartCard("CPU", name, entry))}
                </Box>

                <Box sx={statsStyle.section}>
                    <Box sx={statsStyle.sectionHeader}>
                        <Typography variant="subtitle2" color="textPrimary">NightDriver</Typography>
                        {openedCategories.FPS && (
                            <IconButton size="small" onClick={() => toggleCategory("FPS")}>
                                <Icon fontSize="small">minimize</Icon>
                            </IconButton>
                        )}
                    </Box>
                    {Object.entries(statistics.FPS).map(([name, entry]) => renderChartCard("FPS", name, entry))}
                </Box>
            </Box>

            <Box sx={statsStyle.section}>
                <Box sx={statsStyle.sectionHeader}>
                    <Typography variant="subtitle2" color="textPrimary">Memory</Typography>
                    {openedCategories.Memory && (
                        <IconButton size="small" onClick={() => toggleCategory("Memory")}>
                            <Icon fontSize="small">minimize</Icon>
                        </IconButton>
                    )}
                </Box>
                <Box sx={statsStyle.memoryGrid(memoryEntries.length)}>
                    {memoryEntries.map(([name, entry]) => renderChartCard("Memory", name, entry))}
                </Box>
            </Box>

            <Box sx={statsStyle.section}>
                <Box sx={statsStyle.sectionHeader}>
                    <Typography variant="subtitle2" color="textPrimary">Device Info</Typography>
                    {openedCategories.Device && (
                        <IconButton size="small" onClick={() => toggleCategory("Device")}>
                            <Icon fontSize="small">minimize</Icon>
                        </IconButton>
                    )}
                </Box>
                <Box sx={statsStyle.staticGrid}>
                    {Object.entries(statistics.Device).map(([name, entry]) => (
                        <Box
                            key={`entry-${name}`}
                            sx={statsStyle.card}
                            onClick={() => toggleCategory("Device")}>
                            <StaticStatsPanel
                                detail={openedCategories.Device}
                                name={name}
                                stat={entry} />
                        </Box>
                    ))}
                </Box>
            </Box>
        </Box>
    );
};

StatsPanel.propTypes = {
    open: PropTypes.bool.isRequired,
    addNotification: PropTypes.func.isRequired
};

StatsSettingsDialog.propTypes = {
    statsRefreshRate: PropTypes.number.isRequired,
    setStatsRefreshRate: PropTypes.func.isRequired,
    maxSamples: PropTypes.number.isRequired,
    setMaxSamples: PropTypes.func.isRequired,
    animateChart: PropTypes.bool.isRequired,
    setAnimateChart: PropTypes.func.isRequired,
    open: PropTypes.bool.isRequired,
    setOpen: PropTypes.func.isRequired
};

export default StatsPanel;
