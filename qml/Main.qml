import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: root
    width: 1440
    height: 920
    visible: true
    title: "PaperLearning"
    color: "#f6f7f9"

    property var pendingPaperBefore: ({})
    property var pendingPaperAfter: ({})
    property int pendingPaperId: -1
    property var selectedInnovationIds: []
    property int selectedCombinationId: -1
    property bool copyIntoLibrary: true
    property var visibleInnovationPaperIds: []
    property var allInnovationPaperIds: []
    property int visibleInnovationGroupId: -1
    property real graphZoom: 1.0

    function paperIdsFromModel() {
        var ids = []
        for (var i = 0; i < app.papers.length; ++i)
            ids.push(app.papers[i].id)
        return ids
    }

    function reconcileInnovationPaperVisibility() {
        var currentIds = paperIdsFromModel()
        if (visibleInnovationGroupId !== app.selectedGroupId || allInnovationPaperIds.length === 0) {
            visibleInnovationGroupId = app.selectedGroupId
            allInnovationPaperIds = currentIds
            visibleInnovationPaperIds = currentIds
            return
        }

        var nextVisible = []
        for (var i = 0; i < visibleInnovationPaperIds.length; ++i) {
            if (currentIds.indexOf(visibleInnovationPaperIds[i]) >= 0)
                nextVisible.push(visibleInnovationPaperIds[i])
        }
        for (var j = 0; j < currentIds.length; ++j) {
            if (allInnovationPaperIds.indexOf(currentIds[j]) < 0 && nextVisible.indexOf(currentIds[j]) < 0)
                nextVisible.push(currentIds[j])
        }
        allInnovationPaperIds = currentIds
        visibleInnovationPaperIds = nextVisible
    }

    function paperInnovationsVisible(paperId) {
        return visibleInnovationPaperIds.indexOf(paperId) >= 0
    }

    function setPaperInnovationsVisible(paperId, visible) {
        var papers = visibleInnovationPaperIds.slice()
        var index = papers.indexOf(paperId)
        if (visible && index < 0)
            papers.push(paperId)
        if (!visible && index >= 0)
            papers.splice(index, 1)

        if (!visible) {
            var selected = selectedInnovationIds.slice()
            for (var i = selected.length - 1; i >= 0; --i) {
                for (var j = 0; j < app.innovations.length; ++j) {
                    if (app.innovations[j].id === selected[i] && app.innovations[j].paper_id === paperId) {
                        selected.splice(i, 1)
                        break
                    }
                }
            }
            selectedInnovationIds = selected
        }
        visibleInnovationPaperIds = papers
    }

    Connections {
        target: app
        function onPaperUpdateSuggested(paperId, before, after) {
            pendingPaperId = paperId
            pendingPaperBefore = before
            pendingPaperAfter = after
            updateDialog.open()
        }
        function onSelectedGroupIdChanged() {
            visibleInnovationGroupId = -1
            allInnovationPaperIds = []
            visibleInnovationPaperIds = []
            selectedInnovationIds = []
        }
        function onPapersChanged() {
            reconcileInnovationPaperVisibility()
        }
    }

    FileDialog {
        id: paperDialog
        title: "批量导入论文 PDF"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["PDF files (*.pdf)", "All files (*)"]
        onAccepted: {
            var files = []
            for (var i = 0; i < selectedFiles.length; ++i)
                files.push(selectedFiles[i].toString())
            app.importPapers(files, root.copyIntoLibrary)
        }
    }

    Dialog {
        id: groupDialog
        title: "新建思路分组"
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        width: 420
        ColumnLayout {
            anchors.fill: parent
            TextField { id: groupName; Layout.fillWidth: true; placeholderText: "分组名称" }
            TextArea { id: groupDesc; Layout.fillWidth: true; Layout.preferredHeight: 100; placeholderText: "方向说明" }
        }
        onAccepted: {
            app.addGroup(groupName.text, groupDesc.text)
            groupName.text = ""
            groupDesc.text = ""
        }
    }

    Dialog {
        id: updateDialog
        title: "AI 建议更新论文条目"
        modal: true
        width: 860
        height: 640
        standardButtons: Dialog.NoButton
        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Label {
                text: "AI 认为当前论文条目的部分内容可能需要替换。请核对前后内容后决定是否应用。"
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                RowLayout {
                    width: parent.width
                    spacing: 12
                    TextArea {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        readOnly: true
                        text: JSON.stringify(pendingPaperBefore, null, 2)
                        wrapMode: Text.WordWrap
                        placeholderText: "替换前"
                    }
                    TextArea {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        readOnly: true
                        text: JSON.stringify(pendingPaperAfter, null, 2)
                        wrapMode: Text.WordWrap
                        placeholderText: "替换后"
                    }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button {
                    text: "保留原内容"
                    onClicked: {
                        app.rejectSuggestedPaperUpdate()
                        updateDialog.close()
                    }
                }
                Button {
                    text: "应用更新"
                    highlighted: true
                    onClicked: {
                        app.applySuggestedPaperUpdate(pendingPaperId, pendingPaperAfter)
                        updateDialog.close()
                    }
                }
            }
        }
    }

    header: ToolBar {
        height: 48
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            Label {
                text: "PaperLearning"
                font.pixelSize: 18
                font.bold: true
                color: "#18202a"
            }
            Label {
                text: app.statusMessage
                elide: Text.ElideRight
                color: "#596475"
                Layout.fillWidth: true
            }
            Button {
                text: "设置"
                onClicked: mainTabs.currentIndex = 2
            }
        }
    }

    SplitView {
        anchors.fill: parent
        orientation: Qt.Horizontal

        Rectangle {
            SplitView.preferredWidth: 470
            SplitView.minimumWidth: 390
            color: "#ffffff"
            border.color: "#d8dde6"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: "思路分组"
                        font.pixelSize: 16
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    Button {
                        text: "+"
                        Layout.preferredWidth: 36
                        onClicked: groupDialog.open()
                    }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 230
                    clip: true
                    model: app.groups
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 74
                        radius: 6
                        color: modelData.id === app.selectedGroupId ? "#e6eef9" : "transparent"
                        border.color: modelData.id === app.selectedGroupId ? "#8eb2e8" : "transparent"
                        MouseArea {
                            anchors.fill: parent
                            onClicked: app.selectedGroupId = modelData.id
                        }
                        Column {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 5
                            Text { text: modelData.name; font.bold: true; color: "#1b2430"; elide: Text.ElideRight; width: parent.width }
                            Text { text: modelData.description || "无方向说明"; color: "#697386"; elide: Text.ElideRight; width: parent.width }
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: app.groups.length === 0
                        text: "先新建一个论文方向分组"
                        color: "#7b8494"
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: "论文条目"
                        font.pixelSize: 16
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    Switch {
                        id: copySwitch
                        text: "复制"
                        checked: root.copyIntoLibrary
                        onCheckedChanged: root.copyIntoLibrary = checked
                    }
                    Button {
                        text: "导入"
                        enabled: app.selectedGroupId > 0
                        onClicked: paperDialog.open()
                    }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: app.papers
                    spacing: 8
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 148
                        radius: 8
                        color: modelData.id === app.selectedPaperId ? "#eaf2ff" : "#ffffff"
                        border.color: modelData.id === app.selectedPaperId ? "#8db7ef" : "#dfe4ec"
                        MouseArea {
                            anchors.fill: parent
                            onClicked: app.selectedPaperId = modelData.id
                        }
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8
                            CheckBox {
                                Layout.preferredWidth: 54
                                text: "图"
                                checked: root.paperInnovationsVisible(modelData.id)
                                ToolTip.visible: hovered
                                ToolTip.text: "是否在创新点组合图中显示该论文的创新卡片"
                                onToggled: root.setPaperInnovationsVisible(modelData.id, checked)
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: 5
                                Text { text: modelData.title; font.bold: true; color: "#18202a"; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: modelData.authors || "作者待识别"; color: "#5d6878"; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: modelData.venue_level || "待标注"; color: "#365f91"; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: modelData.translation_status || modelData.status || ""; color: "#7b8494"; Layout.fillWidth: true; elide: Text.ElideRight }
                            }
                            ColumnLayout {
                                Layout.preferredWidth: 88
                                Layout.fillHeight: true
                                spacing: 6
                                Button {
                                    Layout.fillWidth: true
                                    text: "查看原件"
                                    onClicked: app.openPaperFile(modelData.id)
                                }
                                Button {
                                    Layout.fillWidth: true
                                    text: "翻译论文"
                                    onClicked: app.translatePaper(modelData.id)
                                }
                                Button {
                                    Layout.fillWidth: true
                                    text: "翻译对照"
                                    onClicked: app.openPaperTranslation(modelData.id)
                                }
                            }
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: app.selectedGroupId > 0 && app.papers.length === 0
                        text: "该方向下暂无论文"
                        color: "#7b8494"
                    }
                }
                Button {
                    Layout.fillWidth: true
                    text: "删除当前分组"
                    enabled: app.selectedGroupId > 0
                    onClicked: app.deleteGroup(app.selectedGroupId)
                }
            }
        }

        ColumnLayout {
            SplitView.fillWidth: true
            spacing: 0

            TabBar {
                id: mainTabs
                Layout.fillWidth: true
                TabButton { text: "论文工作台" }
                TabButton { text: "创新组合" }
                TabButton { text: "设置" }
            }

            StackLayout {
                currentIndex: mainTabs.currentIndex
                Layout.fillWidth: true
                Layout.fillHeight: true

                PaperLibraryPage {}
                InnovationLabPage {}
                SettingsPage {}
            }
        }
    }

    component SectionTitle: Label {
        font.pixelSize: 17
        font.bold: true
        color: "#17202c"
    }

    component InfoBlock: Rectangle {
        property string title: ""
        property string body: ""
        Layout.fillWidth: true
        radius: 8
        color: "#ffffff"
        border.color: "#dfe4ec"
        clip: true
        implicitHeight: Math.max(100, textColumn.implicitHeight + 24)
        Column {
            id: textColumn
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8
            Text {
                text: title
                font.bold: true
                color: "#263244"
                width: textColumn.width
                wrapMode: Text.WrapAnywhere
            }
            Text {
                text: body || "尚无内容"
                color: "#465364"
                wrapMode: Text.WrapAnywhere
                width: textColumn.width
            }
        }
    }

    component PaperLibraryPage: SplitView {
        orientation: Qt.Horizontal

        ScrollView {
            id: detailsScroll
            SplitView.preferredWidth: 600
            SplitView.minimumWidth: 380
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                id: detailsColumn
                x: 14
                y: 14
                width: Math.max(0, detailsScroll.availableWidth - 28)
                spacing: 12

                property var paper: app.currentPaper

                RowLayout {
                    Layout.fillWidth: true
                    SectionTitle {
                        text: detailsColumn.paper.title || "未选择论文"
                        Layout.fillWidth: true
                    }
                    Button {
                        text: "全文分析"
                        enabled: app.selectedPaperId > 0
                        onClicked: app.analyzePaper(app.selectedPaperId)
                    }
                    Button {
                        text: "删除论文"
                        enabled: app.selectedPaperId > 0
                        onClicked: app.deletePaper(app.selectedPaperId)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: levelEdit
                        Layout.fillWidth: true
                        text: detailsColumn.paper.venue_level || ""
                        placeholderText: "中科院/JCR/CCF 等级，可人工校正"
                    }
                    TextField {
                        id: sourceEdit
                        Layout.fillWidth: true
                        text: detailsColumn.paper.level_source || ""
                        placeholderText: "等级证据来源"
                    }
                    Button {
                        text: "保存等级"
                        enabled: app.selectedPaperId > 0
                        onClicked: app.updatePaperLevel(app.selectedPaperId, levelEdit.text, sourceEdit.text)
                    }
                }
                InfoBlock { title: "文章大致内容"; body: detailsColumn.paper.summary }
                InfoBlock { title: "叙述思路"; body: detailsColumn.paper.narrative }
                InfoBlock { title: "创新点"; body: detailsColumn.paper.innovation_text }
                InfoBlock { title: "创新方法"; body: detailsColumn.paper.method_text }
                InfoBlock { title: "等级证据"; body: detailsColumn.paper.level_source }
                InfoBlock { title: "不确定与需核验"; body: detailsColumn.paper.uncertainty }
                InfoBlock { title: "本地文件"; body: detailsColumn.paper.file_path }
            }
        }

        Rectangle {
            SplitView.fillWidth: true
            SplitView.minimumWidth: 460
            color: "#ffffff"
            border.color: "#d8dde6"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    SectionTitle {
                        text: "当前论文对话"
                        Layout.fillWidth: true
                    }
                    ComboBox {
                        Layout.preferredWidth: 220
                        model: app.conversations
                        textRole: "title"
                        valueRole: "id"
                        currentIndex: indexOfValue(app.selectedConversationId)
                        enabled: app.conversations.length > 0
                        onActivated: app.selectedConversationId = currentValue
                    }
                    Button {
                        text: "新建对话"
                        enabled: app.selectedPaperId > 0
                        onClicked: app.createPaperConversation(app.selectedPaperId, "论文问答")
                    }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 10
                    model: app.messages
                    delegate: Rectangle {
                        width: ListView.view.width
                        implicitHeight: msgText.implicitHeight + 22
                        radius: 8
                        color: modelData.role === "user" ? "#eaf2ff" : "#f8fafc"
                        border.color: "#dfe4ec"
                        Text {
                            id: msgText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.margins: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: (modelData.role === "user" ? "我：\n" : "DeepSeek：\n") + modelData.content
                            wrapMode: Text.WordWrap
                            color: "#222b38"
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: app.selectedPaperId > 0 && app.messages.length === 0
                        text: "新建对话后开始追问当前论文"
                        color: "#7b8494"
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    TextArea {
                        id: paperQuestion
                        Layout.fillWidth: true
                        Layout.preferredHeight: 88
                        placeholderText: "继续追问当前选中的论文"
                        wrapMode: Text.WordWrap
                    }
                    Button {
                        text: "发送"
                        enabled: app.selectedConversationId > 0
                        onClicked: {
                            app.sendPaperMessage(app.selectedConversationId, paperQuestion.text)
                            paperQuestion.text = ""
                        }
                    }
                }
            }
        }
    }

    component PaperChatPage: SplitView {
        orientation: Qt.Horizontal
        Rectangle {
            SplitView.preferredWidth: 300
            color: "#ffffff"
            border.color: "#d8dde6"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                RowLayout {
                    Layout.fillWidth: true
                    SectionTitle { text: "论文对话"; Layout.fillWidth: true }
                    Button {
                        text: "新建"
                        enabled: app.selectedPaperId > 0
                        onClicked: app.createPaperConversation(app.selectedPaperId, "论文问答")
                    }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: app.conversations
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 52
                        radius: 6
                        color: modelData.id === app.selectedConversationId ? "#e6eef9" : "transparent"
                        MouseArea {
                            anchors.fill: parent
                            onClicked: app.selectedConversationId = modelData.id
                        }
                        Text {
                            anchors.fill: parent
                            anchors.margins: 10
                            text: modelData.title
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
        ColumnLayout {
            SplitView.fillWidth: true
            spacing: 10
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 14
                clip: true
                spacing: 10
                model: app.messages
                delegate: Rectangle {
                    width: ListView.view.width
                    implicitHeight: msgText.implicitHeight + 22
                    radius: 8
                    color: modelData.role === "user" ? "#eaf2ff" : "#ffffff"
                    border.color: "#dfe4ec"
                    Text {
                        id: msgText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: (modelData.role === "user" ? "我：\n" : "DeepSeek：\n") + modelData.content
                        wrapMode: Text.WordWrap
                        color: "#222b38"
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 14
                TextArea {
                    id: paperQuestion
                    Layout.fillWidth: true
                    Layout.preferredHeight: 86
                    placeholderText: "继续追问这篇论文"
                    wrapMode: Text.WordWrap
                }
                Button {
                    text: "发送"
                    enabled: app.selectedConversationId > 0
                    onClicked: {
                        app.sendPaperMessage(app.selectedConversationId, paperQuestion.text)
                        paperQuestion.text = ""
                    }
                }
            }
        }
    }

    component InnovationLabPage: SplitView {
        orientation: Qt.Horizontal
        Rectangle {
            SplitView.fillWidth: true
            color: "#f6f7f9"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                RowLayout {
                    Layout.fillWidth: true
                    SectionTitle { text: "创新点组合图"; Layout.fillWidth: true }
                    Label { text: "缩放" }
                    Slider {
                        Layout.preferredWidth: 180
                        from: 0.45
                        to: 1.8
                        value: root.graphZoom
                        onMoved: {
                            root.graphZoom = value
                            linkCanvas.requestPaint()
                        }
                    }
                    Label { text: Math.round(root.graphZoom * 100) + "%" }
                    Button {
                        text: "清空选择"
                        onClicked: {
                            selectedInnovationIds = []
                            linkCanvas.requestPaint()
                        }
                    }
                }
                Rectangle {
                    id: graphBoard
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 8
                    color: "#ffffff"
                    border.color: "#dfe4ec"
                    clip: true
                    Connections {
                        target: root
                        function onVisibleInnovationPaperIdsChanged() { linkCanvas.requestPaint() }
                        function onSelectedInnovationIdsChanged() { linkCanvas.requestPaint() }
                    }
                    Flickable {
                        id: graphFlick
                        anchors.fill: parent
                        anchors.margins: 2
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        contentWidth: graphContent.width * root.graphZoom
                        contentHeight: graphContent.height * root.graphZoom
                        ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                        Item {
                            id: graphContent
                            width: 2600
                            height: 1800
                            scale: root.graphZoom
                            transformOrigin: Item.TopLeft
                            Canvas {
                                id: linkCanvas
                                anchors.fill: parent
                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    ctx.strokeStyle = "#5276a7"
                                    ctx.lineWidth = 2
                                    var selected = []
                                    for (var i = 0; i < cardsRepeater.count; ++i) {
                                        var card = cardsRepeater.itemAt(i)
                                        if (card && card.visible && selectedInnovationIds.indexOf(card.cardId) >= 0) {
                                            selected.push(card)
                                        }
                                    }
                                    for (var j = 0; j < selected.length - 1; ++j) {
                                        ctx.beginPath()
                                        ctx.moveTo(selected[j].x + selected[j].width / 2, selected[j].y + selected[j].height / 2)
                                        ctx.lineTo(selected[j + 1].x + selected[j + 1].width / 2, selected[j + 1].y + selected[j + 1].height / 2)
                                        ctx.stroke()
                                    }
                                }
                            }
                            Repeater {
                                id: cardsRepeater
                                model: app.innovations
                                delegate: Rectangle {
                                    id: card
                                    property int cardId: modelData.id
                                    property int paperId: modelData.paper_id
                                    visible: root.paperInnovationsVisible(paperId)
                                    width: 230
                                    height: 150
                                    x: Math.max(16, modelData.x)
                                    y: Math.max(16, modelData.y)
                                    radius: 8
                                    color: selectedInnovationIds.indexOf(cardId) >= 0 ? "#fff3d6" : "#fdfefe"
                                    border.color: selectedInnovationIds.indexOf(cardId) >= 0 ? "#d89b2b" : "#cfd7e3"
                                    DragHandler {
                                        onActiveChanged: {
                                            if (!active) {
                                                app.updateInnovationPosition(card.cardId, card.x, card.y)
                                                linkCanvas.requestPaint()
                                            }
                                        }
                                    }
                                    TapHandler {
                                        onTapped: {
                                            var arr = selectedInnovationIds.slice()
                                            var idx = arr.indexOf(cardId)
                                            if (idx >= 0)
                                                arr.splice(idx, 1)
                                            else
                                                arr.push(cardId)
                                            selectedInnovationIds = arr
                                            linkCanvas.requestPaint()
                                        }
                                    }
                                    Column {
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 5
                                        Text { text: modelData.stable_label || ("I-" + modelData.id); width: parent.width; font.bold: true; color: "#8a5a13"; elide: Text.ElideRight }
                                        Text { text: modelData.title; width: parent.width; font.bold: true; color: "#1c2634"; elide: Text.ElideRight }
                                        Text { text: modelData.paper_title; width: parent.width; color: "#536174"; elide: Text.ElideRight }
                                        Text { text: modelData.source_section || "位置待核验"; width: parent.width; color: "#6e7a89"; elide: Text.ElideRight }
                                        Text { text: modelData.detail || ""; width: parent.width; height: 46; color: "#344155"; wrapMode: Text.WordWrap; elide: Text.ElideRight }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            SplitView.preferredWidth: 520
            SplitView.minimumWidth: 420
            color: "#ffffff"
            border.color: "#d8dde6"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    SectionTitle { text: "Claude 方向 Agent"; Layout.fillWidth: true }
                    Button {
                        text: "同步项目"
                        enabled: app.selectedGroupId > 0
                        onClicked: app.syncClaudeProject()
                    }
                }
                TextArea {
                    id: tweakText
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92
                    placeholderText: "输入你对创新组合的微调想法，Claude 会读取当前方向项目中的所有论文全文和历史资料"
                    wrapMode: Text.WordWrap
                }
                Button {
                    Layout.fillWidth: true
                    text: "用 Claude 组合并评价"
                    enabled: selectedInnovationIds.length >= 2
                    onClicked: app.evaluateInnovationCombination(selectedInnovationIds, tweakText.text, root.visibleInnovationPaperIds)
                }
                Label { text: "组合历史"; font.bold: true }
                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 190
                    model: app.combinations
                    clip: true
                    spacing: 8
                    delegate: Rectangle {
                        width: ListView.view.width
                        implicitHeight: comboText.implicitHeight + 48
                        radius: 8
                        color: modelData.id === selectedCombinationId ? "#eef5ee" : "#fafbfc"
                        border.color: "#dfe4ec"
                        Column {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 6
                            Text { text: modelData.title; font.bold: true; width: parent.width; elide: Text.ElideRight }
                            Text {
                                id: comboText
                                text: modelData.evaluation
                                width: parent.width
                                maximumLineCount: 6
                                elide: Text.ElideRight
                                wrapMode: Text.WordWrap
                                color: "#3b4654"
                            }
                            Row {
                                spacing: 8
                                Button {
                                    text: "打开对话"
                                    onClicked: {
                                        selectedCombinationId = modelData.id
                                        app.openCombinationConversation(modelData.id)
                                    }
                                }
                                Button { text: "删除"; onClicked: app.deleteCombination(modelData.id) }
                            }
                        }
                    }
                }
                Label { text: "Claude 对话历史"; font.bold: true }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    model: app.messages
                    delegate: Rectangle {
                        width: ListView.view.width
                        implicitHeight: agentMsg.implicitHeight + 22
                        radius: 8
                        color: modelData.role === "user" ? "#eaf2ff" : "#f8fafc"
                        border.color: "#dfe4ec"
                        Text {
                            id: agentMsg
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.margins: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: (modelData.role === "user" ? "我：\n" : "Claude：\n") + modelData.content
                            wrapMode: Text.WrapAnywhere
                            color: "#222b38"
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: app.messages.length === 0
                        text: "打开或创建组合评价后显示 Claude 历史"
                        color: "#7b8494"
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: comboFollowup
                        Layout.fillWidth: true
                        placeholderText: "继续追问选中的 Claude 组合对话"
                    }
                    Button {
                        text: "追问"
                        enabled: selectedCombinationId > 0
                        onClicked: {
                            app.sendCombinationFollowup(selectedCombinationId, comboFollowup.text)
                            comboFollowup.text = ""
                        }
                    }
                }
            }
        }
    }

    component SettingsPage: ScrollView {
        ColumnLayout {
            width: Math.max(parent.width - 40, 720)
            anchors.margins: 20
            spacing: 14
            SectionTitle { text: "DeepSeek 与本地策略" }
            Label { text: "DeepSeek API Key"; font.bold: true }
            TextField {
                id: apiKeyEdit
                Layout.fillWidth: true
                text: app.apiKey
                echoMode: TextInput.Password
                placeholderText: "DeepSeek API Key"
            }
            Label { text: "DeepSeek 模型"; font.bold: true }
            ComboBox {
                id: modelBox
                Layout.preferredWidth: 260
                model: ["deepseek-v4-flash", "deepseek-v4-pro"]
                currentIndex: Math.max(0, model.indexOf(app.model))
            }
            Label { text: "PDF 文本抽取工具 pdftotext.exe 路径"; font.bold: true }
            TextField {
                id: pdftotextPathEdit
                Layout.fillWidth: true
                text: app.pdftotextPath
                placeholderText: "pdftotext.exe 完整路径，留空则使用 PATH"
            }
            Button {
                text: "保存设置"
                onClicked: app.saveSettings(apiKeyEdit.text, modelBox.currentText, pdftotextPathEdit.text)
            }
            Button {
                text: "测试 PDF 工具"
                onClicked: app.testPdfTextTool()
            }
            SectionTitle { text: "Claude Code 方向 Agent" }
            Label { text: "Claude Code 启动路径"; font.bold: true }
            TextField {
                id: claudePathEdit
                Layout.fillWidth: true
                text: app.claudePath
                placeholderText: "claude 命令或 claude.exe 完整路径"
            }
            Label { text: "ANTHROPIC_BASE_URL"; font.bold: true }
            TextField {
                id: claudeBaseUrlEdit
                Layout.fillWidth: true
                text: app.claudeBaseUrl
                placeholderText: "ANTHROPIC_BASE_URL"
            }
            Label { text: "ANTHROPIC_AUTH_TOKEN / DeepSeek API Key"; font.bold: true }
            TextField {
                id: claudeAuthTokenEdit
                Layout.fillWidth: true
                text: app.claudeAuthToken
                echoMode: TextInput.Password
                placeholderText: "ANTHROPIC_AUTH_TOKEN / DeepSeek API Key"
            }
            Label { text: "ANTHROPIC_MODEL 主模型"; font.bold: true }
            TextField {
                id: claudeModelEdit
                Layout.fillWidth: true
                text: app.claudeModel
                placeholderText: "ANTHROPIC_MODEL，例如 deepseek-v4-pro[1m]"
            }
            Label { text: "ANTHROPIC_DEFAULT_SONNET_MODEL"; font.bold: true }
            TextField {
                id: claudeSonnetModelEdit
                Layout.fillWidth: true
                text: app.claudeSonnetModel
                placeholderText: "ANTHROPIC_DEFAULT_SONNET_MODEL"
            }
            Label { text: "ANTHROPIC_DEFAULT_HAIKU_MODEL"; font.bold: true }
            TextField {
                id: claudeHaikuModelEdit
                Layout.fillWidth: true
                text: app.claudeHaikuModel
                placeholderText: "ANTHROPIC_DEFAULT_HAIKU_MODEL"
            }
            Label { text: "CLAUDE_CODE_SUBAGENT_MODEL"; font.bold: true }
            TextField {
                id: claudeSubagentModelEdit
                Layout.fillWidth: true
                text: app.claudeSubagentModel
                placeholderText: "CLAUDE_CODE_SUBAGENT_MODEL"
            }
            Label { text: "CLAUDE_CODE_EFFORT_LEVEL"; font.bold: true }
            TextField {
                id: claudeEffortLevelEdit
                Layout.fillWidth: true
                text: app.claudeEffortLevel
                placeholderText: "CLAUDE_CODE_EFFORT_LEVEL"
            }
            RowLayout {
                Layout.fillWidth: true
                Button {
                    text: "保存 Claude 设置"
                    onClicked: app.saveClaudeSettings(
                        claudePathEdit.text,
                        claudeBaseUrlEdit.text,
                        claudeAuthTokenEdit.text,
                        claudeModelEdit.text,
                        claudeSonnetModelEdit.text,
                        claudeHaikuModelEdit.text,
                        claudeSubagentModelEdit.text,
                        claudeEffortLevelEdit.text
                    )
                }
                Button {
                    text: "测试 Claude"
                    onClicked: app.testClaudeTool()
                }
            }
            InfoBlock { title: "本地资料库"; body: app.dataDir }
            InfoBlock { title: "统一 AI 严谨性策略 reviewer_skill.md"; body: app.reviewerPolicy() }
        }
    }
}
