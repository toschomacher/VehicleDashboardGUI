#include "mainwindow.h"
#include "./ui_mainwindow.h"

#include "CanFrameModel.h"

#include <QHeaderView>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_canFrameModel(new CanFrameModel(this))
{
    ui->setupUi(this);

    // Attach CAN frame model to the table
    ui->canFramesTableView->setModel(m_canFrameModel);

    // Configure table column resizing
    QHeaderView *header =
        ui->canFramesTableView->horizontalHeader();

    // Allow manual resizing of every column
    header->setSectionResizeMode(QHeaderView::Interactive);

    // Do not force the last column to fill remaining space
    header->setStretchLastSection(false);

    // Minimum width for any column
    header->setMinimumSectionSize(40);

    // Initial column widths
    header->resizeSection(CanFrameModel::NumberColumn, 50);
    header->resizeSection(CanFrameModel::TimestampColumn, 100);
    header->resizeSection(CanFrameModel::CanIdColumn, 85);
    header->resizeSection(CanFrameModel::FrameTypeColumn, 85);
    header->resizeSection(CanFrameModel::DlcColumn, 50);
    header->resizeSection(CanFrameModel::DataHexColumn, 250);
    header->resizeSection(CanFrameModel::AsciiColumn, 200);
}

MainWindow::~MainWindow()
{
    delete ui;
}