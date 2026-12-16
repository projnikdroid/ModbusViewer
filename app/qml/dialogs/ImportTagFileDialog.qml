import QtQuick
import QtQuick.Dialogs

import ModbusViewer

// Picks a CSV, JSON or .mbmap.json register-map file and imports it into tagDatabaseModel via
// TagDatabaseController. Which parser runs is decided by file extension.
FileDialog {
    id: root
    title: "Import Register Tag File"
    nameFilters: ["CSV files (*.csv)", "JSON files (*.json)", "mbmap files (*.mbmap.json)", "All files (*)"]

    property var tagDatabaseModel: null

    onAccepted: {
        const path = selectedFile.toString()
        const lowerPath = path.toLowerCase()
        if (lowerPath.endsWith(".mbmap.json")) {
            TagDatabaseController.importMbmap(path, tagDatabaseModel)
        } else if (lowerPath.endsWith(".json")) {
            TagDatabaseController.importJson(path, tagDatabaseModel)
        } else {
            TagDatabaseController.importCsv(path, tagDatabaseModel)
        }
    }
}
