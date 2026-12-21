import { List, ListItem, Typography, Box } from '@mui/material';
import PropTypes from 'prop-types';
import staticStatStyle from './style';

const StaticStatsPanel = props => {
    const { stat, name, detail } = props;
    const entries = Object.entries(stat.stat).filter(entry => entry[1] !== undefined && entry[1] !== '');
    const visibleEntries = detail
        ? entries
        : entries.filter(entry => stat.headerFields.includes(entry[0]));

    return (
        <Box sx={staticStatStyle.root}>
            <Typography variant={detail ? "subtitle1" : "subtitle2"} color="textPrimary">
                {name}
            </Typography>
            <List dense={true} disablePadding={true}>
                {visibleEntries.map(([label, value]) => (
                    <ListItem key={label} disableGutters={true} sx={{ paddingY: "1px", gap: "4px" }}>
                        <Typography variant="caption" color="textSecondary">{label}:</Typography>
                        <Typography
                            variant="caption"
                            color="textPrimary"
                            sx={{ fontFamily: label === "ELF SHA-256" ? "monospace" : "inherit", wordBreak: "break-all" }}>
                            {value}
                        </Typography>
                    </ListItem>
                ))}
            </List>
        </Box>
    );
};

StaticStatsPanel.propTypes = {
    stat: PropTypes.shape({
        stat: PropTypes.object.isRequired,
        headerFields: PropTypes.arrayOf(PropTypes.string).isRequired
    }).isRequired,
    name: PropTypes.string.isRequired,
    detail: PropTypes.bool
};

export default StaticStatsPanel;
