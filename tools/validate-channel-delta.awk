# SPDX-License-Identifier: GPL-2.0-or-later
# Read-only proof for the observed 2.4 GHz controller push format.
# Keep full system_cfg and mgmt_cfg inputs on the AP.
function reject(reason) {
    print "Rejected: " reason > "/dev/stderr"
    failed = 1
    exit 1
}
BEGIN {
    if (ARGC != 5 || from !~ /^(1|6|11)$/ || to !~ /^(1|6|11)$/ || from == to)
        reject("expected four push files and distinct fixed 2.4 GHz channels")
}
FNR == 1 { file++ }
/^[ \t]*($|#)/ { next }
{
    pos = index($0, "=")
    if (!pos) reject("malformed push field")
    key = substr($0, 1, pos - 1)
    if (key !~ /^[a-zA-Z][a-zA-Z0-9_.-]*$/) reject("malformed push key")
    index_key = file SUBSEP key
    if (index_key in fields) reject("duplicate push key")
    fields[index_key] = substr($0, pos + 1)
    if (file == 1 && key ~ /^radio\.[0-9]+\.phyname$/ && fields[index_key] == "wifi0") {
        row = substr(key, 1, length(key) - length(".phyname"))
        matches++
    }
}
END {
    if (failed) exit 1
    if (file != 4 || matches != 1) reject("expected one wifi0 radio and four nonempty files")
    field = row ".channel"
    if (fields[1, field] != from || fields[2, field] != to ||
        fields[1, row ".ieee_mode"] != "11nght20" || fields[1, row ".countrycode"] != "840")
        reject("channel, width, or regulatory profile differs from the requested plan")
    if (length(fields[3, "cfgversion"]) != 16 || length(fields[4, "cfgversion"]) != 16 ||
        fields[3, "cfgversion"] !~ /^[0-9a-f]+$/ || fields[4, "cfgversion"] !~ /^[0-9a-f]+$/ ||
        fields[3, "cfgversion"] == fields[4, "cfgversion"])
        reject("expected distinct controller configuration versions")
    for (index_key in fields) {
        split(index_key, parts, SUBSEP)
        n = parts[1]
        key = parts[2]
        peer = (n % 2 ? n + 1 : n - 1) SUBSEP key
        if (!(peer in fields)) reject("fields added or removed")
        if (fields[index_key] != fields[peer] &&
            !((n <= 2 && key == field) || (n >= 3 && key == "cfgversion")))
            reject("unrelated configuration change")
    }
    printf "{\"preview_only\":true,\"radio\":\"wifi0\",\"from\":%d,\"to\":%d}\n", from, to
}
