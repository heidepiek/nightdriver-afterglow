const statsStyle = {
    root: {
        display: "flex",
        flexDirection: "column",
        gap: "12px",
        width: "100%"
    },
    toolbar: {
        display: "flex",
        flexDirection: "row",
        alignItems: "center",
        justifyContent: "space-between",
        width: "100%"
    },
    topGrid: {
        display: "grid",
        gridTemplateColumns: { xs: "1fr", md: "1fr 1fr" },
        alignItems: "start",
        gap: "12px",
        width: "100%"
    },
    memoryGrid: (count) => ({
        display: "grid",
        gridTemplateColumns: {
            xs: "1fr",
            sm: count >= 2 ? "1fr 1fr" : "1fr",
            lg: `repeat(${Math.max(1, count)}, 1fr)`
        },
        gap: "12px",
        width: "100%"
    }),
    staticGrid: {
        display: "grid",
        gridTemplateColumns: { xs: "1fr", sm: "1fr 1fr", md: "repeat(3, 1fr)" },
        gap: "12px",
        width: "100%"
    },
    section: {
        display: "flex",
        flexDirection: "column",
        gap: "6px",
        width: "100%",
        minWidth: 0
    },
    sectionHeader: {
        display: "flex",
        flexDirection: "row",
        alignItems: "center",
        justifyContent: "space-between",
        borderBottom: "1px solid",
        borderColor: "divider",
        paddingBottom: "2px"
    },
    card: {
        display: "flex",
        flexDirection: "row",
        alignItems: "stretch",
        gap: "8px",
        padding: "8px",
        border: "1px solid",
        borderColor: "divider",
        borderRadius: "4px",
        cursor: "pointer",
        minWidth: 0,
        width: "100%",
        boxSizing: "border-box"
    },
    hidden: {
        display: "none"
    }
};

const statStyle = () => ({
    root: {
        display: 'flex',
        flexDirection: "column"
    }
});

export { statStyle, statsStyle };
