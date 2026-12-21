import { useState, useEffect, useRef } from "react";
import { AreaChart, Area, CartesianGrid, XAxis, YAxis, Tooltip, ResponsiveContainer } from 'recharts';
import { useTheme, Box, Typography, List, ListItem } from "@mui/material";
import PropTypes from 'prop-types';
import areaChartStyle from "./style";

const SERIES_COLORS = ['#4caf50', '#2196f3', '#ff9800', '#e91e63'];

const AreaStat = props => {
    const {
        name,
        rawvalue,
        ignored = [],
        statsAnimateChange,
        maxSamples,
        headerFields = [],
        idleField,
        category,
        detail,
        chartMode = "lines",
        yDomain,
        formatValue
    } = props;

    const theme = useTheme();
    const isStacked = chartMode === "stackedPercent";
    const chartIdPrefix = name.replace(/[^a-zA-Z0-9_-]/g, '_');

    const getChartValues = (value) => Object.entries(value)
        .filter(([key, val]) => !ignored.includes(key) && val !== undefined)
        .reduce((ret, [key, val]) => {
            ret[key] = val;
            return ret;
        }, {});

    const [lastStates, setLastStates] = useState(() => [{
        ...getChartValues(rawvalue),
        ts: Date.now()
    }]);

    const maxSamplesRef = useRef(maxSamples);
    maxSamplesRef.current = maxSamples;

    useEffect(() => {
        const sample = { ...getChartValues(rawvalue), ts: Date.now() };
        setLastStates(prev => {
            const limit = maxSamplesRef.current;
            const next = [...prev, sample];
            return next.length > limit ? next.slice(next.length - limit) : next;
        });
    }, [rawvalue]);

    useEffect(() => {
        setLastStates(prev => (prev.length > maxSamples ? prev.slice(prev.length - maxSamples) : prev));
    }, [maxSamples]);

    const formatDisplay = (val) => {
        if (val === undefined || val === null) {
            return '';
        }
        if (formatValue) {
            return formatValue(val);
        }
        return !Number.isInteger(val) && !Number.isNaN(val) ? val.toFixed(1) : String(val);
    };

    const getSeriesColor = (key, idx) => {
        if (isStacked && key === idleField) {
            return theme.palette.taskManager.idleColor;
        }
        if (category === "Memory") {
            return theme.palette.taskManager[`bcolor${idx + 1}`] || SERIES_COLORS[idx % SERIES_COLORS.length];
        }
        return SERIES_COLORS[idx % SERIES_COLORS.length];
    };

    const sortStats = (a, b) => {
        if (isStacked) {
            return a.name === idleField && b.name !== idleField ? 1 : (a.name !== idleField && b.name === idleField ? -1 : a.name.localeCompare(b.name));
        }
        return a.name.localeCompare(b.name);
    };

    const activeEntries = Object.entries(getChartValues(rawvalue))
        .sort((a, b) => sortStats({ name: a[0] }, { name: b[0] }));

    const getStatTooltip = (data, classes) => {
        if (!data || !data.payload || data.payload.length === 0) {
            return null;
        }
        const total = isStacked
            ? data.payload.reduce((sum, item) => sum + (Number(item.value) || 0), 0)
            : 0;

        return (
            <Box sx={classes.tooltipContent}>
                <Box sx={classes.tooltipHeader}>{data.labelFormatter(data.label)}</Box>
                <List sx={classes.threads}>
                    {[...data.payload]
                        .sort((a, b) => sortStats(a, b))
                        .map(stat => (
                            <ListItem key={stat.name} sx={classes.thread}>
                                <Box sx={classes.threadName} style={{ color: stat.stroke || stat.color }}>
                                    {stat.name}
                                </Box>
                                <Box sx={classes.threadValue}>
                                    {formatDisplay(stat.value)}
                                    {isStacked && total > 0 && (
                                        <Box sx={classes.threadSummary}>
                                            ({((stat.value / total) * 100).toFixed(1)}%)
                                        </Box>
                                    )}
                                </Box>
                            </ListItem>
                        ))}
                </List>
            </Box>
        );
    };

    const chartHeight = detail ? 240 : 90;

    return (
        <Box sx={{ ...areaChartStyle.root, flex: 1, minWidth: 0 }}>
            <Box sx={areaChartStyle.header}>
                <Box sx={{ display: "flex", flexWrap: "wrap", alignItems: "baseline", justifyContent: "space-between", gap: "6px" }}>
                    <Typography color="textPrimary" variant={detail ? "subtitle1" : "subtitle2"}>
                        {name}
                    </Typography>
                    <Box sx={{ display: "flex", flexWrap: "wrap", gap: "8px" }}>
                        {activeEntries
                            .filter(([key]) => !isStacked || key !== idleField)
                            .map(([key, val], idx) => (
                                <Typography key={key} variant="caption" color="textSecondary">
                                    <Box component="span" sx={{ color: getSeriesColor(key, idx), fontWeight: 600 }}>
                                        {key}
                                    </Box>
                                    {": "}
                                    {formatDisplay(val)}
                                </Typography>
                            ))}
                    </Box>
                </Box>
                {detail && headerFields.length > 0 && (
                    <Box sx={{ display: "flex", flexWrap: "wrap", gap: "10px", marginBottom: "4px" }}>
                        {headerFields.map(headerField => (
                            <Typography key={headerField} color="textSecondary" variant="caption">
                                {headerField}: {formatDisplay(rawvalue[headerField])}
                            </Typography>
                        ))}
                    </Box>
                )}
            </Box>
            <Box sx={{ width: "100%", height: chartHeight }}>
                <ResponsiveContainer width="100%" height="100%">
                    <AreaChart
                        data={lastStates}
                        margin={{ top: 4, right: 6, left: 0, bottom: 0 }}
                        stackOffset={isStacked ? "expand" : undefined}>
                        <defs>
                            {activeEntries.map(([key], idx) => {
                                const color = getSeriesColor(key, idx);
                                const gradId = `color-${chartIdPrefix}-${key.replace(/[^a-zA-Z0-9_-]/g, '_')}`;
                                return (
                                    <linearGradient key={gradId} id={gradId} x1="0" y1="0" x2="0" y2="1">
                                        <stop offset="5%" stopColor={color} stopOpacity={isStacked ? 0.8 : 0.25} />
                                        <stop offset="95%" stopColor={color} stopOpacity={0.02} />
                                    </linearGradient>
                                );
                            })}
                        </defs>
                        <XAxis
                            dataKey="ts"
                            hide={!detail}
                            tickFormatter={unixTime => new Date(unixTime).toLocaleTimeString()} />
                        <YAxis
                            hide={!detail && isStacked}
                            domain={isStacked ? [0, 1] : (yDomain || ['auto', 'auto'])}
                            tick={{ fontSize: 10 }}
                            width={detail ? 44 : 36}
                            tickFormatter={val => isStacked ? `${Math.round(val * 100)}%` : String(Math.round(val))} />
                        <CartesianGrid strokeDasharray="3 3" opacity={0.4} />
                        <Tooltip
                            content={data => getStatTooltip(data, areaChartStyle)}
                            labelFormatter={t => new Date(t).toLocaleString()} />
                        {activeEntries.map(([key], idx) => {
                            const color = getSeriesColor(key, idx);
                            const gradId = `color-${chartIdPrefix}-${key.replace(/[^a-zA-Z0-9_-]/g, '_')}`;
                            return (
                                <Area
                                    key={key}
                                    isAnimationActive={statsAnimateChange}
                                    type="monotone"
                                    strokeWidth={isStacked ? 1 : 2}
                                    fillOpacity={1}
                                    fill={`url(#${gradId})`}
                                    stroke={color}
                                    dataKey={key}
                                    stackId={isStacked ? "1" : undefined} />
                            );
                        })}
                    </AreaChart>
                </ResponsiveContainer>
            </Box>
        </Box>
    );
};

AreaStat.propTypes = {
    name: PropTypes.string.isRequired,
    rawvalue: PropTypes.object.isRequired,
    ignored: PropTypes.arrayOf(PropTypes.string),
    statsAnimateChange: PropTypes.bool,
    maxSamples: PropTypes.number.isRequired,
    headerFields: PropTypes.arrayOf(PropTypes.string),
    idleField: PropTypes.string,
    category: PropTypes.string.isRequired,
    detail: PropTypes.bool,
    chartMode: PropTypes.oneOf(["stackedPercent", "lines"]),
    yDomain: PropTypes.array,
    formatValue: PropTypes.func
};

export default AreaStat;
