/* every value the Monitor can show and log, by group, the most wanted first */
/* ids and scales are from BMW's own list for this engine (mevd172y) */
/* all numbers are in steps of the last decimal, so 137 is 13.7 with one decimal */
#ifndef VALUES_H
#define VALUES_H

enum { GROUP_BOOST, GROUP_FUEL, GROUP_IGNITION, GROUP_TEMPERATURES, GROUP_OIL, GROUP_AIR, GROUP_CYLINDERS, GROUP_CAR, GROUPS };
static const char *const groups[GROUPS] = { "Boost", "Fuel", "Ignition", "Temperatures", "Oil and cooling", "Air", "Cylinders", "Car" };

/* how a value is made from x, the answer to id, and y, the answer to id2 */
enum {
    SUM, /* (x * a + y * b + add) / div, rounded */
    SUM_FROM_0, /* the same, but never below 0 */
    PRODUCT /* x * y / div, rounded */
};

struct value {
    const char *key, *name, *brief, *unit; /* at most 12, 22, 10 and 5 letters */
    unsigned char group, decimals;
    short low, high; /* the ends of its bar */
    unsigned char both_ways; /* its bar fills from 0 to either side, not from low */
    short warn; /* from here on it is a warning */
    signed char warn_side; /* 1: at warn and over it, -1: at warn and under it, 0: it has none */
    unsigned char seen; /* this car has answered it, the others may turn out not available */
    /* the reader's part */
    unsigned short id, id2; /* id2 is 0 when it needs only one, and is always the id of another value too */
    unsigned char bytes, has_sign;
    unsigned char fast; /* moves with the driver's foot */
    unsigned char made; /* SUM and so on */
    int a, b, add, div;
    int least, most; /* anything outside is no reading */
};

static const struct value values[] = {
/*  key, name, brief, unit, group, decimals, low, high, both_ways, warn, warn_side, seen,
        id, id2, bytes, has_sign, fast, made, a, b, add, div, least, most */

    /* Boost */
    { "boost", "Boost", "Boost", "psi", GROUP_BOOST, 1, 0, 200, 0, 0, 0, 1,
        0x58DD, 0x4201, 2, 0, 1, SUM_FROM_0, 11331, -5666, 0, 1000000, -120, 450 },
    { "boost_tgt", "Boost target", "Target", "psi", GROUP_BOOST, 1, 0, 200, 0, 0, 0, 1,
        0x4AB0, 0x4201, 2, 0, 1, SUM, 11881, -11881, 0, 2097152, -120, 450 },
    { "boost_err", "Boost error", "Bst err", "psi", GROUP_BOOST, 1, -50, 50, 1, 0, 0, 1,
        0x58DD, 0x4AB0, 2, 0, 1, SUM, 11331, -5666, 0, 1000000, -450, 450 },
    { "wgdc", "Wastegate duty", "WGDC", "%", GROUP_BOOST, 0, 0, 100, 0, 0, 0, 1,
        0x4651, 0, 2, 0, 1, SUM, 25, 0, 0, 16384, 0, 100 },
    { "manifold", "Manifold pressure", "Manifold", "psi", GROUP_BOOST, 1, -150, 200, 1, 0, 0, 1,
        0x580B, 0x4201, 2, 0, 1, SUM, 11881, -11881, 0, 2097152, -150, 450 },
    { "manif_tgt", "Manifold target", "Man tgt", "psi", GROUP_BOOST, 1, -150, 200, 1, 0, 0, 0,
        0x57DB, 0x4201, 2, 0, 1, SUM, 19010, -5941, 0, 1048576, -150, 450 },
    { "boost_dev", "Boost deviation", "Bst dev", "psi", GROUP_BOOST, 1, -50, 50, 1, 0, 0, 0,
        0x4536, 0, 2, 1, 1, SUM, 979, 0, 0, 54000, -450, 450 },
    { "ambient", "Outside air pressure", "Outside", "psi", GROUP_BOOST, 1, 100, 160, 0, 0, 0, 1,
        0x4201, 0, 2, 0, 0, SUM, 5941, 0, 0, 1048576, 70, 170 },

    /* Fuel */
    { "rail", "Fuel rail", "Fuel", "psi", GROUP_FUEL, 0, 0, 3000, 0, 0, 0, 1,
        0x58EF, 0, 2, 0, 1, SUM, 5729, 0, 0, 79000, 0, 4760 },
    { "rail_tgt", "Fuel rail target", "Fuel tgt", "psi", GROUP_FUEL, 0, 0, 3000, 0, 0, 0, 1,
        0x5837, 0, 2, 0, 1, SUM, 5729, 0, 0, 79000, 0, 4760 },
    { "afr", "Air fuel ratio", "AFR", "", GROUP_FUEL, 1, 100, 160, 0, 0, 0, 1,
        0x5889, 0, 2, 0, 1, SUM, 147, 0, 0, 4096, 74, 294 },
    { "afr_tgt", "Air fuel ratio target", "AFR tgt", "", GROUP_FUEL, 1, 100, 160, 0, 0, 0, 0,
        0x5816, 0, 2, 0, 1, SUM, 147, 0, 0, 4096, 74, 294 },
    { "stft", "Short fuel trim", "Short trim", "%", GROUP_FUEL, 1, -150, 150, 1, 0, 0, 1,
        0x4A81, 0, 2, 0, 1, SUM, 125, 0, -4096000, 4096, -600, 600 },
    { "ltft", "Long fuel trim", "Long trim", "%", GROUP_FUEL, 1, -150, 150, 1, 0, 0, 1,
        0x5807, 0, 2, 0, 0, SUM, 125, 0, -4096000, 4096, -600, 600 },
    { "lambda", "Lambda", "Lambda", "", GROUP_FUEL, 2, 70, 110, 0, 0, 0, 1,
        0x5889, 0, 2, 0, 1, SUM, 25, 0, 0, 1024, 50, 200 },
    { "lambda_tgt", "Lambda target", "Lam tgt", "", GROUP_FUEL, 2, 70, 110, 0, 0, 0, 0,
        0x5816, 0, 2, 0, 1, SUM, 25, 0, 0, 1024, 50, 200 },
    { "rail_err", "Fuel rail error", "Fuel err", "psi", GROUP_FUEL, 0, -500, 500, 1, 0, 0, 1,
        0x58EF, 0x5837, 2, 0, 1, SUM, 5729, -5729, 0, 79000, -4760, 4760 },
    { "fuel_low", "Low side fuel pressure", "Fuel low", "psi", GROUP_FUEL, 0, 0, 100, 0, 0, 0, 0,
        0x58F3, 0, 2, 0, 0, SUM, 1784, 0, 0, 123000, 0, 220 },
    { "fuel_use", "Fuel use", "Fuel use", "l/h", GROUP_FUEL, 1, 0, 1200, 0, 0, 0, 0,
        0x4AC0, 0, 2, 0, 1, SUM, 2179, 0, 0, 56000, 0, 2550 },
    { "fuel_level", "Fuel in the tank", "Tank", "l", GROUP_FUEL, 0, 0, 60, 0, 0, 0, 0,
        0x583B, 0, 1, 0, 0, SUM, 1, 0, 0, 1, 0, 100 },
    { "fuel_mass", "Fuel per stroke", "Inj mass", "mg", GROUP_FUEL, 0, 0, 120, 0, 0, 0, 0,
        0x4522, 0, 2, 0, 1, SUM, 1632, 0, 0, 77000, 0, 1000 },
    { "octane", "Learned fuel octane", "Octane", "RON", GROUP_FUEL, 1, 900, 980, 0, 0, 0, 0,
        0x5776, 0, 1, 0, 0, SUM, -35, 0, 125440, 128, 910, 980 },
    { "fuel_temp", "Fuel temperature", "Fuel C", "C", GROUP_FUEL, 0, 0, 100, 0, 0, 0, 0,
        0x59D9, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 143 },
    { "o2_rear", "Rear oxygen sensor", "O2 rear", "V", GROUP_FUEL, 2, 0, 100, 0, 0, 0, 0,
        0x5849, 0, 2, 0, 1, SUM, 125, 0, -25600, 256, -100, 200 },
    { "purge", "Tank vent valve", "Purge", "%", GROUP_FUEL, 0, 0, 100, 0, 0, 0, 0,
        0x4A77, 0, 2, 0, 1, SUM, 25, 0, 0, 16384, 0, 100 },

    /* Ignition */
    { "timing1", "Ignition timing", "Timing 1", "deg", GROUP_IGNITION, 1, -100, 300, 1, 0, 0, 1,
        0x4A49, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -600, 800 },
    { "knock", "Knock seen", "Knock", "", GROUP_IGNITION, 0, 0, 1, 0, 0, 0, 0,
        0x4A36, 0, 1, 0, 1, SUM, 1, 0, 0, 1, 0, 1 },
    { "knock_super", "Super knock seen", "Superknk", "", GROUP_IGNITION, 0, 0, 1, 0, 0, 0, 0,
        0x5728, 0, 1, 0, 1, SUM, 1, 0, 0, 1, 0, 1 },
    { "timing_act", "Ignition timing actual", "Tim act", "deg", GROUP_IGNITION, 1, -100, 300, 1, 0, 0, 0,
        0x59FA, 0, 1, 1, 1, SUM, 15, 0, 0, 2, -600, 800 },
    { "timing_tgt", "Ignition timing target", "Tim tgt", "deg", GROUP_IGNITION, 1, -100, 300, 1, 0, 0, 0,
        0x59FD, 0, 1, 1, 1, SUM, 15, 0, 0, 2, -600, 800 },

    /* Temperatures */
    { "coolant", "Coolant", "Coolant", "C", GROUP_TEMPERATURES, 0, 60, 125, 0, 115, 1, 1,
        0x4300, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 143 },
    { "oil", "Oil temperature", "Oil temp", "C", GROUP_TEMPERATURES, 0, 60, 150, 0, 130, 1, 1,
        0x4402, 0, 2, 0, 0, SUM, 3, 0, -192, 4, -45, 200 },
    { "gearbox", "Gearbox", "Gearbox", "C", GROUP_TEMPERATURES, 0, 40, 130, 0, 115, 1, 1,
        0x4650, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 143 },
    { "intake", "Intake air", "Intake", "C", GROUP_TEMPERATURES, 0, 0, 70, 0, 60, 1, 1,
        0x580F, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 143 },
    { "charge", "Charge air", "Charge", "C", GROUP_TEMPERATURES, 0, 0, 70, 0, 0, 0, 0,
        0x59D4, 0, 2, 0, 0, SUM, 3, 0, -34963, 128, -45, 200 },
    { "outside", "Outside air", "Air temp", "C", GROUP_TEMPERATURES, 0, -20, 50, 0, 0, 0, 0,
        0x5817, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 100 },
    { "radiator", "Radiator coolant", "Radiator", "C", GROUP_TEMPERATURES, 0, 0, 130, 0, 0, 0, 0,
        0x5890, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 143 },
    { "coolant_tgt", "Coolant target", "Cool tgt", "C", GROUP_TEMPERATURES, 0, 60, 125, 0, 0, 0, 0,
        0x4310, 0, 2, 1, 0, SUM, 1, 0, 0, 100, -45, 200 },
    { "oil_sump", "Oil sump temperature", "Oil sump", "C", GROUP_TEMPERATURES, 0, 40, 160, 0, 0, 0, 0,
        0x4425, 0, 2, 1, 0, SUM, 1, 0, 0, 10, -45, 200 },
    { "exhaust", "Exhaust after catalyst", "Exhaust", "C", GROUP_TEMPERATURES, 0, 0, 1000, 0, 0, 0, 0,
        0x582F, 0, 1, 0, 0, SUM, 5, 0, -50, 1, -50, 1225 },
    { "cat_temp", "Main catalyst", "Cat", "C", GROUP_TEMPERATURES, 0, 0, 1000, 0, 0, 0, 0,
        0x5896, 0, 2, 0, 0, SUM, 3, 0, -34963, 128, -50, 1262 },
    { "dme_temp", "Engine computer", "DME temp", "C", GROUP_TEMPERATURES, 0, 0, 120, 0, 0, 0, 0,
        0x5821, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 143 },

    /* Oil and cooling */
    { "oil_press", "Oil pressure", "Oil pres", "psi", GROUP_OIL, 0, 0, 80, 0, 15, -1, 1,
        0x586F, 0x4201, 2, 1, 1, SUM_FROM_0, 2074, -81, 0, 143000, -2, 205 },
    { "oil_ptgt", "Oil pressure target", "Oil tgt", "psi", GROUP_OIL, 0, 0, 80, 0, 0, 0, 0,
        0x5862, 0x4201, 2, 0, 1, SUM_FROM_0, 2074, -81, 0, 143000, -2, 205 },
    { "oil_duty", "Oil pressure valve", "Oil duty", "%", GROUP_OIL, 0, 0, 100, 0, 0, 0, 0,
        0x4AAA, 0, 2, 0, 1, SUM, 25, 0, 0, 16384, 0, 100 },
    { "oil_level", "Oil level", "Oil lvl", "mm", GROUP_OIL, 0, 0, 75, 0, 0, 0, 0,
        0x5865, 0, 1, 0, 0, SUM, 75, 0, 0, 256, 0, 75 },
    { "fan", "Radiator fan", "Fan", "%", GROUP_OIL, 0, 0, 100, 0, 0, 0, 0,
        0x587F, 0, 1, 0, 0, SUM, 25, 0, 0, 64, 0, 100 },
    { "pump_amps", "Water pump current", "Pump A", "A", GROUP_OIL, 1, 0, 400, 0, 0, 0, 0,
        0x58ED, 0, 1, 0, 0, SUM, 5, 0, 0, 1, 0, 1270 },
    { "pump_temp", "Water pump electronics", "Pump C", "C", GROUP_OIL, 0, 0, 120, 0, 0, 0, 0,
        0x58EC, 0, 1, 0, 0, SUM, 1, 0, -50, 1, -45, 205 },

    /* Air */
    { "throttle", "Throttle", "Throttle", "%", GROUP_AIR, 0, 0, 100, 0, 0, 0, 1,
        0x4600, 0, 2, 1, 1, SUM, 25, 0, 0, 1024, -20, 120 },
    { "load", "Engine load", "Load", "%", GROUP_AIR, 0, 0, 180, 0, 0, 0, 1,
        0x5813, 0, 1, 0, 1, SUM, 3, 0, 0, 4, 0, 192 },
    { "load_tgt", "Load target", "Load tgt", "%", GROUP_AIR, 0, 0, 180, 0, 0, 0, 1,
        0x480C, 0, 2, 0, 1, SUM, 3, 0, 0, 128, 0, 400 },
    { "airflow", "Air flow", "Air flow", "g/s", GROUP_AIR, 1, 0, 3000, 0, 0, 0, 1,
        0x4ABC, 0, 2, 0, 1, SUM, 5, 0, 0, 18, 0, 9000 },
    { "air_tgt", "Air flow target", "Air tgt", "g/s", GROUP_AIR, 1, 0, 3000, 0, 0, 0, 0,
        0x57A1, 0, 2, 0, 1, SUM, 5, 0, 0, 18, 0, 9000 },
    { "throt_tgt", "Throttle target", "Thr tgt", "%", GROUP_AIR, 0, 0, 100, 0, 0, 0, 0,
        0x4601, 0, 2, 0, 1, SUM, 25, 0, 0, 16384, 0, 100 },
    { "air_meter", "Air flow at the meter", "Air mtr", "g/s", GROUP_AIR, 1, 0, 3000, 0, 0, 0, 0,
        0x5812, 0, 2, 0, 1, SUM, 5, 0, 0, 18, 0, 9000 },
    { "vanos_in", "Intake VANOS", "VANOS in", "deg", GROUP_AIR, 1, 500, 1200, 0, 0, 0, 0,
        0x452E, 0, 2, 1, 1, SUM, 1, 0, 0, 1, 0, 2000 },
    { "vanos_ex", "Exhaust VANOS", "VANOS ex", "deg", GROUP_AIR, 1, 600, 1150, 0, 0, 0, 0,
        0x452C, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -2000, 2000 },
    { "lift", "Intake valve lift", "Lift", "mm", GROUP_AIR, 2, 0, 1000, 0, 0, 0, 0,
        0x4602, 0, 2, 0, 1, SUM, 1, 0, 0, 10, 0, 1200 },
    { "vanos_in_tgt", "Intake VANOS target", "In tgt", "deg", GROUP_AIR, 1, 500, 1200, 0, 0, 0, 0,
        0x452B, 0, 2, 1, 1, SUM, 1, 0, 0, 1, 0, 2000 },
    { "vanos_ex_tgt", "Exhaust VANOS target", "Ex tgt", "deg", GROUP_AIR, 1, 600, 1150, 0, 0, 0, 0,
        0x452A, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -2000, 2000 },
    { "lift_tgt", "Valve lift target", "Lift tgt", "mm", GROUP_AIR, 2, 0, 1000, 0, 0, 0, 0,
        0x4603, 0, 2, 0, 1, SUM, 1, 0, 0, 10, 0, 1200 },

    /* Cylinders */
    { "timing2", "Timing cylinder 2", "Timing 2", "deg", GROUP_CYLINDERS, 1, -100, 300, 1, 0, 0, 1,
        0x4A4E, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -600, 800 },
    { "timing3", "Timing cylinder 3", "Timing 3", "deg", GROUP_CYLINDERS, 1, -100, 300, 1, 0, 0, 1,
        0x4A4C, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -600, 800 },
    { "timing4", "Timing cylinder 4", "Timing 4", "deg", GROUP_CYLINDERS, 1, -100, 300, 1, 0, 0, 1,
        0x4A4F, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -600, 800 },
    { "timing5", "Timing cylinder 5", "Timing 5", "deg", GROUP_CYLINDERS, 1, -100, 300, 1, 0, 0, 1,
        0x4A4A, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -600, 800 },
    { "timing6", "Timing cylinder 6", "Timing 6", "deg", GROUP_CYLINDERS, 1, -100, 300, 1, 0, 0, 1,
        0x4A4D, 0, 2, 1, 1, SUM, 1, 0, 0, 1, -600, 800 },
    { "knock_ref1", "Knock level cylinder 1", "Knk ref1", "V", GROUP_CYLINDERS, 2, 0, 500, 0, 0, 0, 0,
        0x5883, 0, 2, 0, 1, SUM, 125, 0, 0, 16384, 0, 500 },
    { "knock_ref2", "Knock level cylinder 2", "Knk ref2", "V", GROUP_CYLINDERS, 2, 0, 500, 0, 0, 0, 0,
        0x5894, 0, 2, 0, 1, SUM, 125, 0, 0, 16384, 0, 500 },
    { "knock_ref3", "Knock level cylinder 3", "Knk ref3", "V", GROUP_CYLINDERS, 2, 0, 500, 0, 0, 0, 0,
        0x5885, 0, 2, 0, 1, SUM, 125, 0, 0, 16384, 0, 500 },
    { "knock_ref4", "Knock level cylinder 4", "Knk ref4", "V", GROUP_CYLINDERS, 2, 0, 500, 0, 0, 0, 0,
        0x5888, 0, 2, 0, 1, SUM, 125, 0, 0, 16384, 0, 500 },
    { "knock_ref5", "Knock level cylinder 5", "Knk ref5", "V", GROUP_CYLINDERS, 2, 0, 500, 0, 0, 0, 0,
        0x5895, 0, 2, 0, 1, SUM, 125, 0, 0, 16384, 0, 500 },
    { "knock_ref6", "Knock level cylinder 6", "Knk ref6", "V", GROUP_CYLINDERS, 2, 0, 500, 0, 0, 0, 0,
        0x5886, 0, 2, 0, 1, SUM, 125, 0, 0, 16384, 0, 500 },
    { "misfire1", "Misfires cylinder 1", "Misfire 1", "", GROUP_CYLINDERS, 0, 0, 50, 0, 0, 0, 0,
        0x4B23, 0, 2, 0, 0, SUM, 1, 0, 0, 1, 0, 65535 },
    { "misfire2", "Misfires cylinder 2", "Misfire 2", "", GROUP_CYLINDERS, 0, 0, 50, 0, 0, 0, 0,
        0x4B24, 0, 2, 0, 0, SUM, 1, 0, 0, 1, 0, 65535 },
    { "misfire3", "Misfires cylinder 3", "Misfire 3", "", GROUP_CYLINDERS, 0, 0, 50, 0, 0, 0, 0,
        0x4B25, 0, 2, 0, 0, SUM, 1, 0, 0, 1, 0, 65535 },
    { "misfire4", "Misfires cylinder 4", "Misfire 4", "", GROUP_CYLINDERS, 0, 0, 50, 0, 0, 0, 0,
        0x4B30, 0, 2, 0, 0, SUM, 1, 0, 0, 1, 0, 65535 },
    { "misfire5", "Misfires cylinder 5", "Misfire 5", "", GROUP_CYLINDERS, 0, 0, 50, 0, 0, 0, 0,
        0x4B31, 0, 2, 0, 0, SUM, 1, 0, 0, 1, 0, 65535 },
    { "misfire6", "Misfires cylinder 6", "Misfire 6", "", GROUP_CYLINDERS, 0, 0, 50, 0, 0, 0, 0,
        0x4B32, 0, 2, 0, 0, SUM, 1, 0, 0, 1, 0, 65535 },
    { "rough1", "Roughness cylinder 1", "Rough 1", "1/s2", GROUP_CYLINDERS, 1, -100, 100, 1, 0, 0, 0,
        0x4A30, 0, 2, 1, 1, SUM, 2779, 0, 0, 44000, -2070, 2070 },
    { "rough2", "Roughness cylinder 2", "Rough 2", "1/s2", GROUP_CYLINDERS, 1, -100, 100, 1, 0, 0, 0,
        0x4A31, 0, 2, 1, 1, SUM, 2779, 0, 0, 44000, -2070, 2070 },
    { "rough3", "Roughness cylinder 3", "Rough 3", "1/s2", GROUP_CYLINDERS, 1, -100, 100, 1, 0, 0, 0,
        0x4A32, 0, 2, 1, 1, SUM, 2779, 0, 0, 44000, -2070, 2070 },
    { "rough4", "Roughness cylinder 4", "Rough 4", "1/s2", GROUP_CYLINDERS, 1, -100, 100, 1, 0, 0, 0,
        0x4A33, 0, 2, 1, 1, SUM, 2779, 0, 0, 44000, -2070, 2070 },
    { "rough5", "Roughness cylinder 5", "Rough 5", "1/s2", GROUP_CYLINDERS, 1, -100, 100, 1, 0, 0, 0,
        0x4A34, 0, 2, 1, 1, SUM, 2779, 0, 0, 44000, -2070, 2070 },
    { "rough6", "Roughness cylinder 6", "Rough 6", "1/s2", GROUP_CYLINDERS, 1, -100, 100, 1, 0, 0, 0,
        0x4A35, 0, 2, 1, 1, SUM, 2779, 0, 0, 44000, -2070, 2070 },

    /* Car */
    { "rpm", "Engine speed", "Revs", "rpm", GROUP_CAR, 0, 0, 7000, 0, 0, 0, 1,
        0x4807, 0, 2, 0, 1, SUM, 1, 0, 0, 4, 0, 9000 },
    { "speed", "Speed", "Speed", "km/h", GROUP_CAR, 0, 0, 260, 0, 0, 0, 0,
        0x4AB1, 0, 2, 0, 1, SUM, 1, 0, 0, 128, 0, 350 },
    { "gear", "Gear", "Gear", "", GROUP_CAR, 0, 0, 8, 0, 0, 0, 1,
        0x5881, 0, 1, 0, 1, SUM, 1, 0, 0, 1, 0, 9 },
    { "pedal", "Accelerator pedal", "Pedal", "%", GROUP_CAR, 0, 0, 100, 0, 0, 0, 1,
        0x5814, 0, 1, 0, 1, SUM, 20, 0, 0, 51, 0, 100 },
    { "torque", "Torque", "Torque", "Nm", GROUP_CAR, 0, 0, 500, 0, 0, 0, 1,
        0x5891, 0, 2, 1, 1, SUM, 1, 0, 0, 2, -500, 1200 },
    { "power_hp", "Power estimate", "Power", "hp", GROUP_CAR, 0, 0, 350, 0, 0, 0, 1,
        0x5891, 0x4807, 2, 1, 1, PRODUCT, 0, 0, 0, 56964, -150, 900 },
    { "battery", "Battery", "Battery", "V", GROUP_CAR, 1, 100, 160, 0, 0, 0, 1,
        0x586A, 0, 2, 0, 0, SUM, 1, 0, 24000, 400, 65, 180 },
    { "accel", "Acceleration", "Accel", "g", GROUP_CAR, 2, -100, 100, 1, 0, 0, 0,
        0x4811, 0, 1, 1, 1, SUM, 1133, 0, 0, 512, -300, 300 },
    { "cornering", "Cornering", "Corner", "g", GROUP_CAR, 2, -100, 100, 1, 0, 0, 0,
        0x4812, 0, 2, 1, 1, SUM, 239, 0, 0, 15000, -300, 300 },
    { "brake", "Brake pedal", "Brake", "", GROUP_CAR, 0, 0, 1, 0, 0, 0, 0,
        0x4A60, 0, 1, 0, 1, SUM, 1, 0, 0, 1, 0, 1 },
    { "speed_mph", "Speed in mph", "MPH", "mph", GROUP_CAR, 0, 0, 160, 0, 0, 0, 0,
        0x4AB1, 0, 2, 0, 1, SUM, 233, 0, 0, 48000, 0, 218 },
    { "torque_lbft", "Torque in lb-ft", "Trq lbft", "lb-ft", GROUP_CAR, 0, 0, 370, 0, 0, 0, 1,
        0x5891, 0, 2, 1, 1, SUM, 11801, 0, 0, 32000, -370, 890 },
    { "slope", "Road slope", "Slope", "deg", GROUP_CAR, 1, -150, 150, 1, 0, 0, 0,
        0x480D, 0, 2, 0, 0, SUM, 1, 0, -1280, 2, -450, 450 },
    { "torque_req", "Torque asked for", "Trq req", "%", GROUP_CAR, 0, 0, 100, 0, 0, 0, 0,
        0x58DA, 0, 2, 0, 1, SUM, 25, 0, 0, 16384, 0, 100 },
    { "torque_gbx", "Gearbox torque limit", "Trq gbx", "%", GROUP_CAR, 0, 0, 100, 0, 0, 0, 0,
        0x5893, 0, 2, 0, 1, SUM, 25, 0, 0, 16384, 0, 100 },
    { "flap", "Exhaust flap", "Flap", "", GROUP_CAR, 0, 0, 1, 0, 0, 0, 0,
        0x4A65, 0, 1, 0, 0, SUM, 1, 0, 0, 1, 0, 1 },
    { "fuel_cut", "Coasting fuel cut", "Fuel cut", "", GROUP_CAR, 0, 0, 1, 0, 0, 0, 0,
        0x4AD6, 0, 1, 0, 1, SUM, 1, 0, 0, 1, 0, 1 },
    { "idle_tgt", "Idle speed target", "Idle tgt", "rpm", GROUP_CAR, 0, 0, 2000, 0, 0, 0, 0,
        0x4808, 0, 2, 0, 0, SUM, 1, 0, 0, 4, 0, 9000 },
    { "alt_amps", "Alternator current", "Alt A", "A", GROUP_CAR, 0, 0, 200, 0, 0, 0, 0,
        0x4604, 0, 2, 1, 0, SUM, 1, 0, 0, 8, -400, 400 },
    { "bat_amps", "Battery current", "Bat A", "A", GROUP_CAR, 0, -100, 100, 1, 0, 0, 0,
        0x5852, 0, 2, 0, 0, SUM, 1, 0, -10000, 50, -200, 1000 },
    { "bat_temp", "Battery temperature", "Bat temp", "C", GROUP_CAR, 0, -10, 70, 0, 0, 0, 0,
        0x5854, 0, 1, 0, 0, SUM, 3, 0, -192, 4, -45, 143 },
};
#define VALUES ((int)(sizeof values / sizeof *values))

/* the place of a key in values, -1 when it is not there. In a list a key ends at the next comma */
static inline int find_value(const char *key)
{
    int i, n;
    for (i = 0; i < VALUES; ++i) {
        for (n = 0; values[i].key[n] && values[i].key[n] == key[n]; ++n) ;
        if (!values[i].key[n] && (!key[n] || key[n] == ',' || key[n] == ' ' || key[n] == '\n')) return i;
    }
    return -1;
}

#endif
