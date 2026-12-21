import { useTheme, Box, Typography } from "@mui/material";
import { BarChart, Bar, XAxis, YAxis } from 'recharts';
import PropTypes from 'prop-types';
import barChartStyle from './style';

const BarStat = props => {
    const { name, rawvalue, ignored = [], statsAnimateChange, idleField, category, detail } = props;
    const theme = useTheme();

    const getFillColor = ({ step, isIdle }) => {
        if (isIdle) {
            return theme.palette.taskManager.idleColor;
        }
        return theme.palette.taskManager[`${category === "Memory" ? "b" : ""}color${step + 1}`];
    };

    const sortStats = (a, b) => {
        return a === idleField && b !== idleField ? 1 : (a !== idleField && b === idleField ? -1 : a.localeCompare(b));
    };

    const entries = Object.entries(rawvalue)
        .filter(([key]) => !["name", ...ignored].includes(key));
    const usedTotal = entries
        .filter(([key]) => key !== idleField)
        .reduce((sum, [, val]) => sum + (Number(val) || 0), 0);
    const grandTotal = entries
        .reduce((sum, [, val]) => sum + (Number(val) || 0), 0);
    const percentText = grandTotal > 0 ? `${((usedTotal / grandTotal) * 100).toFixed(0)}%` : '—';

    return (
        <Box sx={{ ...barChartStyle.summary, flexShrink: 0 }}>
            <BarChart
                height={detail ? 240 : 90}
                width={detail ? 48 : 34}
                data={[entries.reduce((ret, [key, val]) => {
                    ret[key] = val;
                    return ret;
                }, { name })]}>
                <XAxis hide={true} dataKey="name" />
                <YAxis hide={true} />
                {Object.keys(rawvalue)
                    .filter(field => !ignored.includes(field))
                    .sort(sortStats)
                    .map((field, idx) => (
                        <Bar
                            dataKey={field}
                            key={field}
                            stackId="a"
                            fill={getFillColor({ step: idx, isIdle: field === idleField })}
                            isAnimationActive={statsAnimateChange}
                            fillOpacity={1} />
                    ))}
            </BarChart>
            <Typography variant="caption" color="textPrimary">{percentText}</Typography>
        </Box>
    );
};

BarStat.propTypes = {
    name: PropTypes.string.isRequired,
    rawvalue: PropTypes.object.isRequired,
    ignored: PropTypes.arrayOf(PropTypes.string),
    statsAnimateChange: PropTypes.bool,
    idleField: PropTypes.string,
    category: PropTypes.string.isRequired,
    detail: PropTypes.bool
};

export default BarStat;
