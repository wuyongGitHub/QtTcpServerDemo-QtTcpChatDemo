#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QMessageBox> // 消息提示框
#include <QLineEdit>   // 单行输入框（用于绑定回车发送）

/**
 * =====================================================================
 * 文件：mainwindow.cpp
 * 说明：TCP 客户端主窗口类的实现
 * =====================================================================
 *
 * 【整体执行流程】
 *   1. 程序启动 → 构造 MainWindow：
 *        - 初始化界面，获取本机 IPv4 地址并填入下拉框 comboBoxIP；
 *        - 创建 QTcpSocket 对象 tcpclient；
 *        - 将 tcpclient 的 connected / disconnected / readyRead / error
 *          四个信号连接到对应槽函数（在构造函数中一次性连接，避免重复连接）。
 *
 *   2. 用户点击“连接服务器”：
 *        - 判断当前是否已连接，已连接则提示并返回；
 *        - 读取 IP 与端口，调用 connectToHost() 发起连接。
 *
 *   3. 连接成功 → connected 信号 → onConnected()：显示服务器信息并更新按钮状态。
 *   4. 连接失败 → error 信号 → onSocketError()：显示错误原因。
 *
 *   5. 用户点击“发送消息”或输入框回车：
 *        - 先判断是否已连接，未连接则提示并返回；
 *        - 读取输入框内容，追加换行符后写入 tcpclient 发送给服务器。
 *
 *   6. 服务器发来数据 → readyRead 信号 → onReadyRead()：按行读取并显示。
 *   7. 断开连接 → disconnected 信号 → onDisconnected()：显示提示并更新按钮。
 *   8. 关闭窗口 → closeEvent()：若仍连接则主动断开，再关闭窗口。
 * =====================================================================
 */

/**
 * @brief 构造函数：初始化界面、创建套接字、连接信号槽
 *
 * @param parent 父窗口指针
 */
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);                 // 构建并初始化界面控件

    tcpclient = new QTcpSocket(this);  // 创建 TCP 客户端套接字

    // —— 连接套接字信号到槽函数 ——
    // 使用新式信号槽语法（函数指针），编译器可在编译期检查信号/槽签名是否匹配，
    // 避免旧式 SIGNAL/SLOT 宏因拼写错误只能在运行期才发现的问题。
    connect(tcpclient, &QTcpSocket::connected,    this, &MainWindow::onConnected);    // 连接成功
    connect(tcpclient, &QTcpSocket::disconnected, this, &MainWindow::onDisconnected); // 断开连接
    connect(tcpclient, &QTcpSocket::readyRead,    this, &MainWindow::onReadyRead);    // 数据可读

    // error 信号与 error() 成员函数同名重载，需用 QOverload 显式指定信号版本
    connect(tcpclient,
            QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
            this,
            &MainWindow::onSocketError);          // 连接出错

    // 输入框回车即发送消息，提升操作便捷性
    connect(ui->inputMsg, &QLineEdit::returnPressed,
            this, &MainWindow::on_sendMsgbtn_clicked);

    // 获取本机 IPv4 地址并填入下拉框，方便直接连接本机服务器
    QString strip = getlocalip();
    if (!strip.isEmpty()) {
        ui->comboBoxIP->addItem(strip);
    }

    // 初始状态：未连接 → 禁用“断开”按钮
    updateConnectState();
}

/**
 * @brief 析构函数
 * 释放界面对象 ui 所占用的内存资源，防止内存泄漏。
 * 注意：tcpclient 由 QObject 父对象机制自动管理，无需手动 delete。
 */
MainWindow::~MainWindow()
{
    delete ui;
}

/**
 * @brief 获取本机 IPv4 地址
 *
 * 实现思路：
 *   1. 通过 QHostInfo::localHostName() 获取本机主机名；
 *   2. 通过 QHostInfo::fromName() 解析主机名，得到该主机的所有 IP 地址列表；
 *   3. 遍历地址列表，找出第一个 IPv4 协议地址并返回。
 *
 * @return 本机第一个 IPv4 地址字符串；若没有找到则返回空字符串
 */
QString MainWindow::getlocalip()
{
    QString hostname = QHostInfo::localHostName();      // 获取本机主机名
    QHostInfo hostinfo = QHostInfo::fromName(hostname); // 根据主机名解析出地址信息

    QString localip = "";                               // 用于保存最终结果
    QList<QHostAddress> addlist = hostinfo.addresses(); // 得到该主机的所有地址列表

    // 若地址列表不为空，则遍历查找第一个 IPv4 地址
    if (!addlist.isEmpty()) {
        for (int i = 0; i < addlist.size(); i++) {
            QHostAddress ahost = addlist.at(i);         // 取出第 i 个地址
            // 判断该地址是否为 IPv4 协议（过滤掉 IPv6 地址）
            if (QAbstractSocket::IPv4Protocol == ahost.protocol()) {
                localip = ahost.toString();             // 转成字符串保存
                break;                                  // 找到后立即跳出循环
            }
        }
    }
    return localip;                                     // 返回结果
}

/**
 * @brief 根据当前连接状态统一刷新“连接/断开”按钮的可用状态
 *
 * 已连接：禁用“连接”按钮，启用“断开”按钮；
 * 未连接：启用“连接”按钮，禁用“断开”按钮。
 */
void MainWindow::updateConnectState()
{
    bool connected = (tcpclient->state() == QAbstractSocket::ConnectedState);
    ui->ConnectBtn->setEnabled(!connected);
    ui->DisconnectBtn->setEnabled(connected);
}

/**
 * @brief “连接服务器”按钮点击槽
 *
 * 功能：
 *   1. 若当前已连接，给出提示并直接返回，避免重复连接；
 *   2. 读取下拉框中的服务器地址和端口；
 *   3. 调用 connectToHost() 发起异步连接。
 */
void MainWindow::on_ConnectBtn_clicked()
{
    // 已处于连接状态，无需重复连接
    if (tcpclient->state() == QAbstractSocket::ConnectedState) {
        ui->dispMsg->append("[提示] 已经连接，请勿重复连接");
        return;
    }

    QString addr = ui->comboBoxIP->currentText();  // 获取服务器地址
    quint16 port = ui->spinBoxPort->value();       // 获取服务器端口

    // 显示正在连接的提示
    ui->dispMsg->append("[提示] 正在连接 " + addr + ":" + QString::number(port) + " ...");

    // 发起异步连接（成功/失败分别由 connected / error 信号通知）
    tcpclient->connectToHost(addr, port);
}

/**
 * @brief “断开服务器”按钮点击槽
 *
 * 若当前处于已连接状态，则主动断开与服务器的连接。
 * 断开后会触发 disconnected 信号，由 onDisconnected() 更新界面。
 */
void MainWindow::on_DisconnectBtn_clicked()
{
    if (tcpclient->state() == QAbstractSocket::ConnectedState) {
        tcpclient->disconnectFromHost();
    }
}

/**
 * @brief “发送消息”按钮点击槽（也绑定输入框回车）
 *
 * 功能：
 *   1. 先判断是否已连接，未连接则提示并返回；
 *   2. 读取输入框内容，空内容则不发送；
 *   3. 在消息框回显发送内容，清空输入框；
 *   4. 将内容转为 UTF-8 字节流并追加换行符后发送（换行符便于对端按行读取）。
 */
void MainWindow::on_sendMsgbtn_clicked()
{
    // 未连接时无法发送，给出提示
    if (tcpclient->state() != QAbstractSocket::ConnectedState) {
        ui->dispMsg->append("[提示] 未连接服务器，无法发送消息");
        return;
    }

    QString strmsg = ui->inputMsg->text();  // 读取输入框内容
    if (strmsg.isEmpty()) {
        return;                             // 空内容不发送
    }

    ui->dispMsg->append("[out] " + strmsg); // 回显发送内容
    ui->inputMsg->clear();                  // 清空输入框

    QByteArray data = strmsg.toUtf8();      // 转为 UTF-8 字节流
    data.append("\n");                      // 末尾追加换行符
    tcpclient->write(data);                 // 发送数据
}

/**
 * @brief 连接成功槽（由 connected 信号触发）
 *
 * 功能：显示连接成功提示、服务器 IP 和端口，并更新按钮状态。
 */
void MainWindow::onConnected()
{
    ui->dispMsg->append("********** 已连接到服务器 **********");
    ui->dispMsg->append("服务器地址：" + tcpclient->peerAddress().toString());
    ui->dispMsg->append("服务器端口：" + QString::number(tcpclient->peerPort()));
    updateConnectState();
}

/**
 * @brief 断开连接槽（由 disconnected 信号触发）
 *
 * 功能：显示断开提示，并更新按钮状态。
 */
void MainWindow::onDisconnected()
{
    ui->dispMsg->append("********** 已断开与服务器的连接 **********");
    updateConnectState();
}

/**
 * @brief 数据可读槽（由 readyRead 信号触发）
 *
 * 功能：只要缓冲区中还能读出一整行（以换行符结尾），就循环读取，
 *       去掉首尾空白后以 "[in] " 前缀显示到消息框。
 */
void MainWindow::onReadyRead()
{
    while (tcpclient->canReadLine()) {
        ui->dispMsg->append("[in] " + tcpclient->readLine().trimmed());
    }
}

/**
 * @brief 连接出错槽（由 error 信号触发）
 *
 * 功能：在消息框显示具体的错误原因（如主机不可达、连接被拒绝等）。
 *
 * @param error 套接字错误枚举值（此处未逐一处理，统一显示错误字符串）
 */
void MainWindow::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    ui->dispMsg->append("[错误] " + tcpclient->errorString());
}

/**
 * @brief 窗口关闭事件处理
 *
 * 功能：
 *   1. 若仍处于连接状态，则主动断开与服务器的连接；
 *   2. 调用 waitForDisconnected() 短暂等待断开完成（最多 1 秒），
 *      确保缓冲数据被冲刷出去，避免程序退出时数据丢失；
 *   3. 调用 accept() 接受关闭事件，使窗口正常关闭。
 *
 * @param event 关闭事件对象
 */
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (tcpclient->state() == QAbstractSocket::ConnectedState) {
        tcpclient->disconnectFromHost();
        tcpclient->waitForDisconnected(1000); // 最多等待 1 秒
    }
    event->accept();
}
