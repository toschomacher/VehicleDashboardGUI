
#include "mainwindow.h"
#include "./ui_mainwindow.h"

#include "canframemodel.h"
#include "canbusmanager.h"
#include "canidstatisticsmodel.h"

#include <QCanBusFrame>
#include <QHeaderView>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QComboBox>
#include <QTimer>
#include <QStatusBar>
#include <QDebug>
#include <QScrollBar>
#include <QItemSelectionModel>
#include <QLabel>
#include <QFormLayout>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QAbstractItemView>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSplitter>
#include <QHBoxLayout>
#include <QByteArray>

// ============================
// DBC SIGNAL DECODING HELPERS
// ============================

static quint64 makeDbcMessageKey(quint32 canId, bool extended)
{
    return (static_cast<quint64>(extended) << 32) |
           static_cast<quint64>(canId);
}

static bool extractDbcSignal(
    const DbcSignal &signal,
    const QByteArray &payload,
    quint64 &rawValue,
    qint64 &signedRawValue,
    double &physicalValue)
{
    if (signal.startBit < 0 ||
        signal.bitLength <= 0 ||
        signal.bitLength > 64)
    {
        return false;
    }

    const int payloadBitCount = payload.size() * 8;
    rawValue = 0;

    if (signal.littleEndian)
    {
        // DBC Intel: startBit identifies the signal LSB.
        for (int i = 0; i < signal.bitLength; ++i)
        {
            const int bitPosition = signal.startBit + i;

            if (bitPosition < 0 || bitPosition >= payloadBitCount)
                return false;

            const int byteIndex = bitPosition / 8;
            const int bitInByte = bitPosition % 8;

            const quint8 byteValue =
                static_cast<quint8>(payload.at(byteIndex));

            const quint64 bit =
                (byteValue >> bitInByte) & 0x01U;

            rawValue |= (bit << i);
        }
    }
    else
    {
        // DBC Motorola: startBit identifies the signal MSB.
        // After bit 0, jump to bit 7 of the next byte.
        int bitPosition = signal.startBit;

        for (int i = 0; i < signal.bitLength; ++i)
        {
            if (bitPosition < 0 || bitPosition >= payloadBitCount)
                return false;

            const int byteIndex = bitPosition / 8;
            const int bitInByte = bitPosition % 8;

            const quint8 byteValue =
                static_cast<quint8>(payload.at(byteIndex));

            const quint64 bit =
                (byteValue >> bitInByte) & 0x01U;

            rawValue = (rawValue << 1) | bit;

            if (bitInByte == 0)
                bitPosition += 15;
            else
                --bitPosition;
        }
    }

    if (signal.isSigned)
    {
        const quint64 signBit =
            quint64(1) << (signal.bitLength - 1);

        if ((rawValue & signBit) != 0)
        {
            if (signal.bitLength == 64)
            {
                signedRawValue =
                    -1 - static_cast<qint64>(~rawValue);
            }
            else
            {
                const quint64 modulus =
                    quint64(1) << signal.bitLength;

                signedRawValue =
                    -static_cast<qint64>(modulus - rawValue);
            }
        }
        else
        {
            signedRawValue = static_cast<qint64>(rawValue);
        }

        physicalValue =
            static_cast<double>(signedRawValue) * signal.factor +
            signal.offset;
    }
    else
    {
        signedRawValue = 0;

        physicalValue =
            static_cast<double>(rawValue) * signal.factor +
            signal.offset;
    }

    return true;
}

// ============================
// CONSTRUCTOR
// ============================

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_canFrameModel(new CanFrameModel(this))
    , m_canBusManager(new CanBusManager(this))
    , m_canIdStatisticsModel(new CanIdStatisticsModel(this))
    , m_canIdStatisticsProxy(new QSortFilterProxyModel(this))
    , m_statisticsTimer(new QTimer(this))
{
    ui->setupUi(this);

    // Initial connection status
    ui->connectionStatusValue->setText(
        "<span style='color:#d93025;'>●</span> Disconnected");

    // ============================
    // CAN FRAME TABLE
    // ============================

    ui->canFramesTableView->setModel(m_canFrameModel);

    QHeaderView *header =
        ui->canFramesTableView->horizontalHeader();

    // Allow manual resizing of all columns
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setStretchLastSection(false);
    header->setMinimumSectionSize(40);

    header->resizeSection(CanFrameModel::NumberColumn, 50);
    header->resizeSection(CanFrameModel::TimestampColumn, 120);
    header->resizeSection(CanFrameModel::CanIdColumn, 85);
    header->resizeSection(CanFrameModel::FrameTypeColumn, 85);
    header->resizeSection(CanFrameModel::DlcColumn, 50);
    header->resizeSection(CanFrameModel::DataHexColumn, 250);
    header->resizeSection(CanFrameModel::AsciiColumn, 150);

    // ============================
    // FRAME INSPECTOR PANEL
    // ============================

    QVBoxLayout *inspectorLayout =
        new QVBoxLayout(ui->frameInspectorPanel);

    inspectorLayout->setContentsMargins(6, 6, 6, 6);
    inspectorLayout->setSpacing(8);

    QLabel *inspectorTitle =
        new QLabel("Frame Inspector", ui->frameInspectorPanel);

    QFont inspectorTitleFont = inspectorTitle->font();
    inspectorTitleFont.setBold(true);
    inspectorTitleFont.setPointSize(inspectorTitleFont.pointSize() + 1);
    inspectorTitle->setFont(inspectorTitleFont);

    inspectorLayout->addWidget(inspectorTitle);

    // Frame metadata
    QGroupBox *detailsGroup =
        new QGroupBox("Frame details", ui->frameInspectorPanel);

    QFormLayout *detailsLayout =
        new QFormLayout(detailsGroup);

    detailsLayout->setFieldGrowthPolicy(
        QFormLayout::AllNonFixedFieldsGrow);

    const auto createValueLabel = [](QWidget *parent)
    {
        QLabel *label = new QLabel("--", parent);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        return label;
    };

    m_inspectorFrameNumberValue = createValueLabel(detailsGroup);
    m_inspectorTimestampValue = createValueLabel(detailsGroup);
    m_inspectorCanIdValue = createValueLabel(detailsGroup);
    m_inspectorFormatValue = createValueLabel(detailsGroup);
    m_inspectorFrameTypeValue = createValueLabel(detailsGroup);
    m_inspectorDlcValue = createValueLabel(detailsGroup);

    detailsLayout->addRow("Frame #:", m_inspectorFrameNumberValue);
    detailsLayout->addRow("Timestamp:", m_inspectorTimestampValue);
    detailsLayout->addRow("CAN ID:", m_inspectorCanIdValue);
    detailsLayout->addRow("Format:", m_inspectorFormatValue);
    detailsLayout->addRow("Frame type:", m_inspectorFrameTypeValue);
    detailsLayout->addRow("DLC:", m_inspectorDlcValue);

    inspectorLayout->addWidget(detailsGroup);

    // Payload overview and individual bytes
    QGroupBox *payloadGroup =
        new QGroupBox("Payload bytes", ui->frameInspectorPanel);

    QVBoxLayout *payloadLayout =
        new QVBoxLayout(payloadGroup);

    m_inspectorPayloadHexValue = createValueLabel(payloadGroup);
    m_inspectorPayloadHexValue->setText("--");
    payloadLayout->addWidget(m_inspectorPayloadHexValue);

    m_inspectorBytesTable = new QTableWidget(payloadGroup);
    m_inspectorBytesTable->setColumnCount(3);
    m_inspectorBytesTable->setHorizontalHeaderLabels(
        {"Byte", "Hex", "Binary"});
    m_inspectorBytesTable->setEditTriggers(
        QAbstractItemView::NoEditTriggers);
    m_inspectorBytesTable->setSelectionMode(
        QAbstractItemView::NoSelection);
    m_inspectorBytesTable->setFocusPolicy(Qt::NoFocus);
    m_inspectorBytesTable->verticalHeader()->setVisible(false);
    m_inspectorBytesTable->horizontalHeader()->setSectionResizeMode(
        QHeaderView::Interactive);
    m_inspectorBytesTable->horizontalHeader()->setStretchLastSection(true);
    m_inspectorBytesTable->setColumnWidth(0, 42);
    m_inspectorBytesTable->setColumnWidth(1, 48);
    m_inspectorBytesTable->setMinimumHeight(150);

    payloadLayout->addWidget(m_inspectorBytesTable);

    inspectorLayout->addWidget(payloadGroup, 1);

    // Update the inspector whenever the selected CAN frame changes.
    connect(
        ui->canFramesTableView->selectionModel(),
        &QItemSelectionModel::selectionChanged,
        this,
        [this]()
        {
            updateFrameInspector();
        }
        );

    // Clear the inspector after the displayed frame list is reset.
    connect(
        m_canFrameModel,
        &QAbstractItemModel::modelReset,
        this,
        [this]()
        {
            updateFrameInspector();
        }
        );

    // ============================
    // DECODED SIGNALS TAB
    // ============================

    QVBoxLayout *decodedLayout =
        new QVBoxLayout(ui->decodedSignalsPage);

    decodedLayout->setContentsMargins(6, 6, 6, 6);
    decodedLayout->setSpacing(6);

    m_decodedSignalsStatusLabel =
        new QLabel(
            "Load a DBC file in the Message Database tab to decode live signals.",
            ui->decodedSignalsPage);

    m_decodedSignalsStatusLabel->setWordWrap(true);
    decodedLayout->addWidget(m_decodedSignalsStatusLabel);

    m_decodedSignalsTable =
        new QTableWidget(ui->decodedSignalsPage);

    m_decodedSignalsTable->setColumnCount(8);
    m_decodedSignalsTable->setHorizontalHeaderLabels(
        {"CAN ID", "Format", "Message", "Signal",
         "Raw value", "Physical value", "Unit", "Last update (s)"});

    m_decodedSignalsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_decodedSignalsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_decodedSignalsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_decodedSignalsTable->setAlternatingRowColors(true);
    m_decodedSignalsTable->verticalHeader()->setVisible(false);
    m_decodedSignalsTable->horizontalHeader()->setSectionResizeMode(
        QHeaderView::Interactive);
    m_decodedSignalsTable->horizontalHeader()->setStretchLastSection(true);
    m_decodedSignalsTable->setSortingEnabled(false);

    m_decodedSignalsTable->setColumnWidth(0, 110);
    m_decodedSignalsTable->setColumnWidth(1, 90);
    m_decodedSignalsTable->setColumnWidth(2, 150);
    m_decodedSignalsTable->setColumnWidth(3, 160);
    m_decodedSignalsTable->setColumnWidth(4, 100);
    m_decodedSignalsTable->setColumnWidth(5, 120);
    m_decodedSignalsTable->setColumnWidth(6, 70);

    decodedLayout->addWidget(m_decodedSignalsTable, 1);

    // ============================
    // CAN ID STATISTICS TABLE
    // ============================

    m_canIdStatisticsProxy->setSourceModel(m_canIdStatisticsModel);
    m_canIdStatisticsProxy->setSortRole(Qt::UserRole);
    m_canIdStatisticsProxy->setDynamicSortFilter(true);

    ui->canIdStatisticsTableView->setModel(m_canIdStatisticsProxy);
    ui->canIdStatisticsTableView->setSortingEnabled(true);
    ui->canIdStatisticsTableView->setAlternatingRowColors(true);
    ui->canIdStatisticsTableView->setSelectionBehavior(
        QAbstractItemView::SelectRows);
    ui->canIdStatisticsTableView->setSelectionMode(
        QAbstractItemView::SingleSelection);

    QHeaderView *statisticsHeader =
        ui->canIdStatisticsTableView->horizontalHeader();

    statisticsHeader->setSectionResizeMode(QHeaderView::Interactive);
    statisticsHeader->setStretchLastSection(true);
    statisticsHeader->setMinimumSectionSize(60);

    statisticsHeader->resizeSection(
        CanIdStatisticsModel::CanIdColumn, 120);
    statisticsHeader->resizeSection(
        CanIdStatisticsModel::FormatColumn, 100);
    statisticsHeader->resizeSection(
        CanIdStatisticsModel::FrameCountColumn, 110);
    statisticsHeader->resizeSection(
        CanIdStatisticsModel::FramesPerSecondColumn, 105);
    statisticsHeader->resizeSection(
        CanIdStatisticsModel::AveragePeriodColumn, 130);
    statisticsHeader->resizeSection(
        CanIdStatisticsModel::DlcColumn, 75);
    statisticsHeader->resizeSection(
        CanIdStatisticsModel::FirstSeenColumn, 120);
    statisticsHeader->resizeSection(
        CanIdStatisticsModel::LastSeenColumn, 120);

    // ============================
    // MESSAGE DATABASE TAB
    // ============================

    QVBoxLayout *databaseLayout = new QVBoxLayout(ui->messageDatabasePage);
    databaseLayout->setContentsMargins(6, 6, 6, 6);
    databaseLayout->setSpacing(6);

    QHBoxLayout *databaseToolbar = new QHBoxLayout();
    QPushButton *loadDbcButton =
        new QPushButton("Load DBC...", ui->messageDatabasePage);

    m_dbcFileLabel =
        new QLabel("No DBC file loaded", ui->messageDatabasePage);
    m_dbcFileLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_dbcFileLabel->setWordWrap(true);

    databaseToolbar->addWidget(loadDbcButton);
    databaseToolbar->addWidget(m_dbcFileLabel, 1);
    databaseLayout->addLayout(databaseToolbar);

    QSplitter *databaseSplitter =
        new QSplitter(Qt::Vertical, ui->messageDatabasePage);

    QGroupBox *messagesGroup =
        new QGroupBox("Messages", databaseSplitter);
    QVBoxLayout *messagesLayout = new QVBoxLayout(messagesGroup);

    m_dbcMessagesTable = new QTableWidget(messagesGroup);
    m_dbcMessagesTable->setColumnCount(6);
    m_dbcMessagesTable->setHorizontalHeaderLabels(
        {"CAN ID", "Format", "Message", "DLC", "Transmitter", "Signals"});
    m_dbcMessagesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_dbcMessagesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_dbcMessagesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_dbcMessagesTable->setAlternatingRowColors(true);
    m_dbcMessagesTable->verticalHeader()->setVisible(false);
    m_dbcMessagesTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_dbcMessagesTable->horizontalHeader()->setStretchLastSection(true);
    m_dbcMessagesTable->setSortingEnabled(false);
    m_dbcMessagesTable->setColumnWidth(0, 115);
    m_dbcMessagesTable->setColumnWidth(1, 90);
    m_dbcMessagesTable->setColumnWidth(2, 170);
    m_dbcMessagesTable->setColumnWidth(3, 55);
    m_dbcMessagesTable->setColumnWidth(4, 110);
    messagesLayout->addWidget(m_dbcMessagesTable);

    QGroupBox *signalsGroup =
        new QGroupBox("Signals in selected message", databaseSplitter);
    QVBoxLayout *signalsLayout = new QVBoxLayout(signalsGroup);

    m_dbcSignalsTable = new QTableWidget(signalsGroup);
    m_dbcSignalsTable->setColumnCount(11);
    m_dbcSignalsTable->setHorizontalHeaderLabels(
        {"Signal", "Start bit", "Length", "Byte order", "Signedness",
         "Factor", "Offset", "Minimum", "Maximum", "Unit", "Receiver(s)"});
    m_dbcSignalsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_dbcSignalsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_dbcSignalsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_dbcSignalsTable->setAlternatingRowColors(true);
    m_dbcSignalsTable->verticalHeader()->setVisible(false);
    m_dbcSignalsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_dbcSignalsTable->horizontalHeader()->setStretchLastSection(true);
    m_dbcSignalsTable->setSortingEnabled(false);
    m_dbcSignalsTable->setColumnWidth(0, 145);
    m_dbcSignalsTable->setColumnWidth(1, 75);
    m_dbcSignalsTable->setColumnWidth(2, 65);
    m_dbcSignalsTable->setColumnWidth(3, 105);
    m_dbcSignalsTable->setColumnWidth(4, 85);
    m_dbcSignalsTable->setColumnWidth(5, 75);
    m_dbcSignalsTable->setColumnWidth(6, 75);
    m_dbcSignalsTable->setColumnWidth(7, 80);
    m_dbcSignalsTable->setColumnWidth(8, 80);
    m_dbcSignalsTable->setColumnWidth(9, 75);
    signalsLayout->addWidget(m_dbcSignalsTable);

    databaseSplitter->addWidget(messagesGroup);
    databaseSplitter->addWidget(signalsGroup);
    databaseSplitter->setStretchFactor(0, 1);
    databaseSplitter->setStretchFactor(1, 1);
    databaseLayout->addWidget(databaseSplitter, 1);

    connect(loadDbcButton, &QPushButton::clicked,
            this, &MainWindow::loadDbcFile);

    connect(m_dbcMessagesTable, &QTableWidget::currentCellChanged,
            this, [this](int currentRow, int, int, int)
            {
                showDbcSignals(currentRow);
            });

    // ============================
    // CAN INTERFACE SELECTION
    // ============================

    refreshCanInterfaces();

    ui->canInterfaceCombo->setEditable(true);

    // ============================
    // CONNECT BUTTON
    // ============================

    connect(
        ui->connectButton,
        &QPushButton::clicked,
        this,
        &MainWindow::toggleCanConnection
        );

    // ============================
    // CAN ID FILTER
    // ============================

    connect(
        ui->applyFilterButton,
        &QPushButton::clicked,
        this,
        &MainWindow::applyCanFilter
        );

    // ============================
    // CAN CONNECTION EVENTS
    // ============================

    connect(
        m_canBusManager,
        &CanBusManager::connectionStateChanged,
        this,
        [this](bool connected, const QString &message)
        {
            const QString colour =
                connected ? "#188038" : "#d93025";

            const QString status =
                connected ? "Connected" : "Disconnected";

            ui->connectionStatusValue->setText(
                QString("<span style='color:%1;'>●</span> %2")
                    .arg(colour, status));

            ui->connectButton->setText(
                connected ? "Disconnect" : "Connect");

            ui->canInterfaceCombo->setEnabled(!connected);
            ui->bitrateCombo->setEnabled(!connected);

            ui->statusbar->showMessage(message, 5000);
        }
        );

    connect(
        m_canBusManager,
        &CanBusManager::frameReceived,
        this,
        &MainWindow::handleCanFrame
        );

    connect(
        m_canBusManager,
        &CanBusManager::errorOccurred,
        this,
        &MainWindow::handleCanError
        );

    // ============================
    // STATISTICS TIMER
    // ============================

    connect(
        m_statisticsTimer,
        &QTimer::timeout,
        this,
        &MainWindow::updateStatistics
        );

    m_statisticsTimer->start(1000);
}

// ============================
// DESTRUCTOR
// ============================

MainWindow::~MainWindow()
{
    delete ui;
}

// ============================
// REFRESH CAN INTERFACES
// ============================

void MainWindow::refreshCanInterfaces()
{
    const QString previousInterface =
        ui->canInterfaceCombo->currentText();

    QString error;

    const QStringList interfaces =
        m_canBusManager->availableInterfaces(&error);

    ui->canInterfaceCombo->clear();

    if (interfaces.isEmpty())
    {
        // Allow manual entry, e.g. can0 or vcan0
        ui->canInterfaceCombo->setEditText(
            previousInterface.isEmpty()
                ? QStringLiteral("can0")
                : previousInterface);

        if (!error.isEmpty())
            ui->statusbar->showMessage(error, 8000);
        else
            ui->statusbar->showMessage(
                "No SocketCAN interfaces detected. "
                "You can enter an interface name manually.",
                8000);

        return;
    }

    ui->canInterfaceCombo->addItems(interfaces);

    const int previousIndex =
        ui->canInterfaceCombo->findText(previousInterface);

    if (previousIndex >= 0)
        ui->canInterfaceCombo->setCurrentIndex(previousIndex);
}

// ============================
// CONNECT / DISCONNECT
// ============================

void MainWindow::toggleCanConnection()
{
    if (m_canBusManager->isConnected())
    {
        m_canBusManager->disconnectFromInterface();
        return;
    }

    const QString interfaceName =
        ui->canInterfaceCombo->currentText().trimmed();

    // Show yellow status while the connection is being established
    ui->connectionStatusValue->setText(
        "<span style='color:#e0a000;'>●</span> Connecting...");

    QString error;

    if (!m_canBusManager->connectToInterface(
            interfaceName, &error))
    {
        ui->connectionStatusValue->setText(
            "<span style='color:#f29900;'>●</span> Error");

        handleCanError(error);

        return;
    }

    ui->statusbar->showMessage(
        QString("Opening CAN interface %1...")
            .arg(interfaceName));
}

// ============================
// APPLY CAN ID FILTER
// ============================

void MainWindow::applyCanFilter()
{
    const bool filterEnabled =
        ui->enableFilterCheckBox->isChecked();

    quint32 canId = 0;
    quint32 mask = 0x7FF;

    CanFrameModel::FrameFormatFilter frameFormat =
        CanFrameModel::FrameFormatFilter::Both;

    switch (ui->frameFormatFilterCombo->currentIndex())
    {
    case 1:
        frameFormat = CanFrameModel::FrameFormatFilter::Standard;
        break;

    case 2:
        frameFormat = CanFrameModel::FrameFormatFilter::Extended;
        break;

    default:
        frameFormat = CanFrameModel::FrameFormatFilter::Both;
        break;
    }

    const QString frameFormatName =
        ui->frameFormatFilterCombo->currentText();

    if (filterEnabled)
    {
        const QString idText =
            ui->filterIdEdit->text().trimmed();

        const QString maskText =
            ui->filterMaskEdit->text().trimmed();

        bool idValid = false;
        bool maskValid = false;

        canId = idText.toUInt(&idValid, 0);
        mask = maskText.toUInt(&maskValid, 0);

        // Standard CAN identifiers are limited to 11 bits.
        const quint32 maximumCanId =
            frameFormat == CanFrameModel::FrameFormatFilter::Standard
                ? 0x7FF
                : 0x1FFFFFFF;

        if (idText.isEmpty() ||
            !idValid ||
            canId > maximumCanId)
        {
            ui->statusbar->showMessage(
                frameFormat == CanFrameModel::FrameFormatFilter::Standard
                    ? "Invalid standard CAN ID. Enter a value between "
                      "0 and 0x7FF."
                    : "Invalid CAN ID. Enter a value between "
                      "0 and 0x1FFFFFFF.",
                8000);
            return;
        }

        // Validate the mask (maximum 29-bit mask)
        if (maskText.isEmpty() ||
            !maskValid ||
            mask > 0x1FFFFFFF)
        {
            ui->statusbar->showMessage(
                "Invalid CAN mask. Enter a decimal or hexadecimal "
                "value between 0 and 0x1FFFFFFF.",
                8000);
            return;
        }
    }

    m_canFrameModel->setCanIdFilter(
        filterEnabled,
        canId,
        mask,
        frameFormat);

    if (filterEnabled)
    {
        ui->statusbar->showMessage(
            QString("CAN filter enabled: ID 0x%1, Mask 0x%2, Format: %3")
                .arg(QString::number(canId, 16).toUpper(),
                     QString::number(mask, 16).toUpper(),
                     frameFormatName),
            8000);
    }
    else
    {
        ui->statusbar->showMessage(
            "CAN ID filter disabled. Displaying all captured frames.",
            8000);
    }
}

// ============================
// HANDLE RECEIVED CAN FRAME
// ============================

void MainWindow::handleCanFrame(
    const QCanBusFrame &frame,
    double timestampSeconds)
{
    CanFrameData data;

    data.timestampSeconds = timestampSeconds;

    data.canId = frame.frameId();

    data.payload = frame.payload();

    data.dlc = static_cast<int>(frame.payload().size());

    data.extended = frame.hasExtendedFrameFormat();

    data.remote =
        frame.frameType() == QCanBusFrame::RemoteRequestFrame;

    data.error =
        frame.frameType() == QCanBusFrame::ErrorFrame;

    // Preserve auto-scroll only when the user was already at the bottom.
    QScrollBar *scrollBar =
        ui->canFramesTableView->verticalScrollBar();

    const bool wasAtBottom =
        scrollBar->value() >= scrollBar->maximum();

    // Add frame to the CAN Frames table.
    m_canFrameModel->appendFrame(data);

    // Continue following incoming frames when the user was at the bottom.
    if (wasAtBottom)
    {
        ui->canFramesTableView->scrollToBottom();
    }

    // Update per-ID statistics independently of the display filter.
    m_canIdStatisticsModel->recordFrame(
        frame.frameId(),
        frame.hasExtendedFrameFormat(),
        static_cast<int>(frame.payload().size()));

    // Decode the frame using any matching loaded DBC message.
    decodeIncomingFrame(frame, timestampSeconds);

    // Update statistics counters
    ++m_totalFrames;

    ++m_framesSinceLastUpdate;

    // Track unique IDs, distinguishing standard and extended IDs
    const QString idPrefix =
        frame.hasExtendedFrameFormat()
            ? QStringLiteral("E:")
            : QStringLiteral("S:");

    m_uniqueCanIds.insert(
        idPrefix + QString::number(frame.frameId(), 16));
}

// ============================
// LOAD DBC FILE
// ============================

void MainWindow::loadDbcFile()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this, "Load CAN database", QString(),
        "DBC files (*.dbc);;All files (*)");

    if (filePath.isEmpty())
        return;

    QString error;
    QStringList warnings;

    if (!m_dbcParser.loadFile(filePath, &error, &warnings))
    {
        QMessageBox::warning(this, "DBC loading failed", error);
        return;
    }

    m_dbcFileLabel->setText(QFileInfo(filePath).fileName());
    populateDbcMessages();
    populateDecodedSignals();

    if (!m_dbcParser.messages().isEmpty())
    {
        m_dbcMessagesTable->selectRow(0);
        showDbcSignals(0);
    }

    int totalSignals = 0;
    for (const DbcMessage &message : m_dbcParser.messages())
        totalSignals += message.signalDefinitions.size();

    QString status = QString("Loaded %1: %2 messages, %3 signals")
                         .arg(QFileInfo(filePath).fileName())
                         .arg(m_dbcParser.messages().size())
                         .arg(totalSignals);

    if (!warnings.isEmpty())
        status += QString(" (%1 definitions skipped)").arg(warnings.size());

    ui->statusbar->showMessage(status, 10000);
}

void MainWindow::populateDbcMessages()
{
    const auto &messages = m_dbcParser.messages();
    m_dbcMessagesTable->setRowCount(messages.size());

    for (int row = 0; row < messages.size(); ++row)
    {
        const DbcMessage &message = messages.at(row);
        const int width = message.extended ? 8 : 3;
        const QString canId = QStringLiteral("0x") +
            QString::number(message.canId, 16)
                .rightJustified(width, QLatin1Char('0')).toUpper();

        const QStringList values = {
            canId,
            message.extended ? QStringLiteral("Extended") : QStringLiteral("Standard"),
            message.name,
            QString::number(message.dlc),
            message.transmitter,
            QString::number(message.signalDefinitions.size())
        };

        for (int column = 0; column < values.size(); ++column)
        {
            auto *item = new QTableWidgetItem(values.at(column));
            item->setTextAlignment(Qt::AlignCenter);
            m_dbcMessagesTable->setItem(row, column, item);
        }
    }

    if (messages.isEmpty())
        m_dbcSignalsTable->setRowCount(0);
}

void MainWindow::showDbcSignals(int messageRow)
{
    const auto &messages = m_dbcParser.messages();
    if (messageRow < 0 || messageRow >= messages.size())
    {
        m_dbcSignalsTable->setRowCount(0);
        return;
    }

    const DbcMessage &message = messages.at(messageRow);
    m_dbcSignalsTable->setRowCount(message.signalDefinitions.size());

    for (int row = 0; row < message.signalDefinitions.size(); ++row)
    {
        const DbcSignal &signal = message.signalDefinitions.at(row);
        const QStringList values = {
            signal.name,
            QString::number(signal.startBit),
            QString::number(signal.bitLength),
            signal.littleEndian ? QStringLiteral("Little endian") : QStringLiteral("Big endian"),
            signal.isSigned ? QStringLiteral("Signed") : QStringLiteral("Unsigned"),
            QString::number(signal.factor, 'g', 8),
            QString::number(signal.offset, 'g', 8),
            QString::number(signal.minimum, 'g', 8),
            QString::number(signal.maximum, 'g', 8),
            signal.unit,
            signal.receivers
        };

        for (int column = 0; column < values.size(); ++column)
        {
            auto *item = new QTableWidgetItem(values.at(column));
            item->setTextAlignment(Qt::AlignCenter);
            m_dbcSignalsTable->setItem(row, column, item);
        }
    }
}

// ============================
// POPULATE DECODED SIGNALS TABLE
// ============================

void MainWindow::populateDecodedSignals()
{
    m_decodedSignalEntries.clear();
    m_decodedSignalRowsByMessage.clear();

    const QVector<DbcMessage> &messages = m_dbcParser.messages();

    for (const DbcMessage &message : messages)
    {
        const quint64 key =
            makeDbcMessageKey(message.canId, message.extended);

        for (const DbcSignal &signal : message.signalDefinitions)
        {
            DecodedSignalRuntimeEntry entry;
            entry.canId = message.canId;
            entry.extended = message.extended;
            entry.messageName = message.name;
            entry.signal = signal;

            const int row = m_decodedSignalEntries.size();
            m_decodedSignalEntries.append(entry);
            m_decodedSignalRowsByMessage[key].append(row);
        }
    }

    m_decodedSignalsTable->setRowCount(m_decodedSignalEntries.size());

    for (int row = 0; row < m_decodedSignalEntries.size(); ++row)
    {
        const DecodedSignalRuntimeEntry &entry =
            m_decodedSignalEntries.at(row);

        const int idWidth = entry.extended ? 8 : 3;

        const QString canId =
            QStringLiteral("0x") +
            QString::number(entry.canId, 16)
                .rightJustified(idWidth, QLatin1Char('0'))
                .toUpper();

        const QStringList values =
            {
                canId,
                entry.extended
                    ? QStringLiteral("Extended")
                    : QStringLiteral("Standard"),
                entry.messageName,
                entry.signal.name,
                QStringLiteral("--"),
                QStringLiteral("--"),
                entry.signal.unit,
                QStringLiteral("--")
            };

        for (int column = 0; column < values.size(); ++column)
        {
            QTableWidgetItem *item =
                new QTableWidgetItem(values.at(column));

            item->setTextAlignment(Qt::AlignCenter);
            m_decodedSignalsTable->setItem(row, column, item);
        }
    }

    if (m_decodedSignalEntries.isEmpty())
    {
        m_decodedSignalsStatusLabel->setText(
            "The loaded DBC file contains no supported signal definitions.");
    }
    else
    {
        m_decodedSignalsStatusLabel->setText(
            QString("Loaded %1 signals. Values update when matching CAN frames arrive.")
                .arg(m_decodedSignalEntries.size()));
    }
}

// ============================
// DECODE INCOMING CAN FRAME
// ============================

void MainWindow::decodeIncomingFrame(
    const QCanBusFrame &frame,
    double timestampSeconds)
{
    const quint64 key =
        makeDbcMessageKey(
            frame.frameId(),
            frame.hasExtendedFrameFormat());

    const auto rowsIt =
        m_decodedSignalRowsByMessage.constFind(key);

    if (rowsIt == m_decodedSignalRowsByMessage.cend())
        return;

    const QVector<int> &rows = rowsIt.value();

    for (int row : rows)
    {
        if (row < 0 || row >= m_decodedSignalEntries.size())
            continue;

        const DbcSignal &signal =
            m_decodedSignalEntries.at(row).signal;

        quint64 rawValue = 0;
        qint64 signedRawValue = 0;
        double physicalValue = 0.0;

        if (!extractDbcSignal(
                signal,
                frame.payload(),
                rawValue,
                signedRawValue,
                physicalValue))
        {
            if (m_decodedSignalsTable->item(row, 4))
                m_decodedSignalsTable->item(row, 4)->setText("DLC too short");

            if (m_decodedSignalsTable->item(row, 5))
                m_decodedSignalsTable->item(row, 5)->setText("--");

            continue;
        }

        const QString rawText = signal.isSigned
            ? QString::number(signedRawValue)
            : QString::number(static_cast<qulonglong>(rawValue));

        if (m_decodedSignalsTable->item(row, 4))
            m_decodedSignalsTable->item(row, 4)->setText(rawText);

        if (m_decodedSignalsTable->item(row, 5))
            m_decodedSignalsTable->item(row, 5)->setText(
                QString::number(physicalValue, 'g', 10));

        if (m_decodedSignalsTable->item(row, 7))
            m_decodedSignalsTable->item(row, 7)->setText(
                QString::number(timestampSeconds, 'f', 3));
    }
}

// ============================
// UPDATE FRAME INSPECTOR
// ============================

void MainWindow::updateFrameInspector()
{
    const QModelIndexList selectedRows =
        ui->canFramesTableView->selectionModel()->selectedRows();

    if (selectedRows.isEmpty())
    {
        m_inspectorFrameNumberValue->setText("--");
        m_inspectorTimestampValue->setText("--");
        m_inspectorCanIdValue->setText("--");
        m_inspectorFormatValue->setText("--");
        m_inspectorFrameTypeValue->setText("--");
        m_inspectorDlcValue->setText("--");
        m_inspectorPayloadHexValue->setText("--");
        m_inspectorBytesTable->setRowCount(0);
        return;
    }

    CanFrameData frame;

    if (!m_canFrameModel->getVisibleFrame(
            selectedRows.first().row(), frame))
    {
        m_inspectorFrameNumberValue->setText("--");
        m_inspectorTimestampValue->setText("--");
        m_inspectorCanIdValue->setText("--");
        m_inspectorFormatValue->setText("--");
        m_inspectorFrameTypeValue->setText("--");
        m_inspectorDlcValue->setText("--");
        m_inspectorPayloadHexValue->setText("--");
        m_inspectorBytesTable->setRowCount(0);
        return;
    }

    const int idWidth = frame.extended ? 8 : 3;

    const QString formattedCanId =
        QStringLiteral("0x") +
        QString::number(frame.canId, 16)
            .rightJustified(idWidth, QLatin1Char('0'))
            .toUpper();

    const QString frameType =
        frame.error
            ? QStringLiteral("Error frame")
            : (frame.remote
                   ? QStringLiteral("Remote request")
                   : QStringLiteral("Data frame"));

    m_inspectorFrameNumberValue->setText(
        QString::number(frame.number));

    m_inspectorTimestampValue->setText(
        QString::number(frame.timestampSeconds, 'f', 6) +
        QStringLiteral(" s"));

    m_inspectorCanIdValue->setText(formattedCanId);

    m_inspectorFormatValue->setText(
        frame.extended
            ? QStringLiteral("Extended (29-bit)")
            : QStringLiteral("Standard (11-bit)"));

    m_inspectorFrameTypeValue->setText(frameType);

    m_inspectorDlcValue->setText(QString::number(frame.dlc));

    if (frame.payload.isEmpty())
    {
        m_inspectorPayloadHexValue->setText("(no payload)");
    }
    else
    {
        m_inspectorPayloadHexValue->setText(
            QString::fromLatin1(
                frame.payload.toHex(' ').toUpper()));
    }

    m_inspectorBytesTable->setRowCount(frame.payload.size());

    for (int i = 0; i < frame.payload.size(); ++i)
    {
        const auto byteValue =
            static_cast<unsigned char>(frame.payload.at(i));

        const QString hexValue =
            QString::number(byteValue, 16)
                .rightJustified(2, QLatin1Char('0'))
                .toUpper();

        const QString binaryValue =
            QString::number(byteValue, 2)
                .rightJustified(8, QLatin1Char('0'));

        const QStringList values =
            {
                QString::number(i),
                hexValue,
                binaryValue
            };

        for (int column = 0; column < values.size(); ++column)
        {
            QTableWidgetItem *item =
                new QTableWidgetItem(values.at(column));

            item->setTextAlignment(Qt::AlignCenter);

            m_inspectorBytesTable->setItem(i, column, item);
        }
    }
}

// ============================
// UPDATE STATISTICS
// ============================

void MainWindow::updateStatistics()
{
    ui->framesReceivedValue->setText(
        QString::number(m_totalFrames));

    ui->framesPerSecondValue->setText(
        QString::number(m_framesSinceLastUpdate));

    ui->uniqueCanIdsValue->setText(
        QString::number(m_uniqueCanIds.size()));

    // Bus load will be implemented once we have
    // reliable bitrate and frame-length calculations.
    ui->busLoadValue->setText("--");

    // Refresh the per-ID frames/sec values.
    m_canIdStatisticsModel->updateRates();

    m_framesSinceLastUpdate = 0;
}

// ============================
// HANDLE CAN ERRORS
// ============================

void MainWindow::handleCanError(const QString &message)
{
    qWarning() << "CAN error:" << message;

    ui->statusbar->showMessage(
        QString("CAN error: %1").arg(message),
        10000);
}
