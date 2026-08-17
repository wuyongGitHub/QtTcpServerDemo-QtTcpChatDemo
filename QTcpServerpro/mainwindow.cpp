#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QMessageBox> // 消息提示框
#include <QLineEdit>   // 单行输入框（用于绑定回车发送）

/**
 * =====================================================================
 * 文件：mainwindow.cpp
 * 说明：TCP 服务器主窗口类的实现
 * =====================================================================
 *
 * 【整体执行流程】
 *   1. 程序启动 → 构造 MainWindow：
 *        - 初始化界面，获取本机 IPv4 地址并填入下拉框 comboBoxIP；
 *        - 创建 QTcpServer 对象 tcpserver；
 *        - 将 tcpserver 的 newConnection 信号连接到 newconnection() 槽。
 *
 *   2. 用户点击“启动服务”：
 *        - 读取 IP 与端口，调用 listen() 开始监听；
 *        - 监听失败时弹出错误提示并返回；
 *        - 成功后显示监听地址/端口，并切换按钮状态。
 *
 *   3. 客户端发起连接 → QTcpServer 发出 newConnection 信号 → newconnection()：
 *        - 取出新连接的套接字，加入 clientList 统一管理；
 *        - 为该套接字绑定 disconnected / readyRead / error 信号；
 *        - 显示客户端上线信息（IP、端口、当前在线数）。
 *
 *   4. 客户端发来数据 → 该套接字发出 readyRead 信号 → socketreaddata()：
 *        - 借助 sender() 定位具体客户端；
 *        - 按行读取数据并以 "[in] " 前缀显示。
 *
 *   5. 用户点击“发送消息”：
 *        - 若没有在线客户端则提示并返回；
 *        - 将消息广播给所有已连接的客户端。
 *
 *   6. 客户端断开 → 该套接字发出 disconnected 信号 → clientdisconnect()：
 *        - 显示下线提示；
 *        - 从 clientList 移除并 deleteLater() 释放套接字。
 *
 *   7. 用户点击“停止服务”或关闭窗口：
 *        - 停止监听，并主动断开所有在线客户端。
 *
 * 【相比单客户端版的改进】
 *   - 使用 QList<QTcpSocket*> 管理多个客户端，可同时服务多个连接；
 *   - 发送消息支持广播，所有客户端都能收到；
 *   - 监听失败、无客户端可发等情况均有友好提示，避免崩溃；
 *   - 新增 error 信号处理，异常时有明确的错误信息。
 * =====================================================================
 */

/**
 * @brief 构造函数：初始化界面、创建服务器、连接信号槽
 *
 * @param parent 父窗口指针
 */
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);                     // 构建并初始化界面控件

    QString strip = GetLocalIpAddress();   // 获取本机 IPv4 地址
    ui->comboBoxIP->addItem(strip);        // 把 IP 地址加入下拉框

    tcpserver = new QTcpServer(this);      // 创建 TCP 服务器对象

    // 连接“有新连接到来”信号到 newconnection() 槽
    // 使用新式语法（函数指针），可在编译期检查信号/槽签名是否正确
    connect(tcpserver, &QTcpServer::newConnection, this, &MainWindow::newconnection);

    // 输入框回车即发送消息，提升操作便捷性
    connect(ui->inputMsg, &QLineEdit::returnPressed,
            this, &MainWindow::on_send_btn_clicked);
}

/**
 * @brief 析构函数
 * 释放界面对象 ui 所占用的内存资源。
 * 注意：tcpserver 及所有客户端套接字均由 QObject 父对象机制 / deleteLater 管理，
 *       此处无需手动 delete。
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
QString MainWindow::GetLocalIpAddress()
{
    QString hostname = QHostInfo::localHostName();      // 获取本机主机名
    QHostInfo hostinfo = QHostInfo::fromName(hostname); // 根据主机名解析出地址信息

    QString localip = "";                               // 用于保存最终结果
    QList<QHostAddress> addresslist = hostinfo.addresses(); // 得到该主机的所有地址列表

    // 若地址列表不为空，则遍历查找第一个 IPv4 地址
    if (!addresslist.isEmpty()) {
        for (int i = 0; i < addresslist.count(); i++) {
            QHostAddress addrhost = addresslist.at(i);  // 取出第 i 个地址
            // 判断该地址是否为 IPv4 协议（过滤掉 IPv6 地址）
            if (QAbstractSocket::IPv4Protocol == addrhost.protocol()) {
                localip = addrhost.toString();          // 转成字符串保存
                break;                                  // 找到后立即跳出循环
            }
        }
    }
    return localip;                                     // 返回结果
}

/**
 * @brief 从 QObject::sender() 中取出触发当前槽函数的客户端套接字
 *
 * 说明：多个客户端套接字共用同一组槽函数（clientdisconnect / socketreaddata /
 *       socketError），当某个信号触发时，需要通过 sender() 判断具体来源。
 *
 * @return 触发信号的客户端套接字指针；类型不匹配时返回 nullptr
 */
QTcpSocket *MainWindow::currentSocket()
{
    return qobject_cast<QTcpSocket*>(sender());
}

/**
 * @brief 接受新连接的处理槽（由 newConnection 信号驱动）
 *
 * 功能：
 *   1. 循环调用 nextPendingConnection() 取出所有待处理的连接
 *      （同一时刻可能有多个客户端同时连入）；
 *   2. 将新套接字加入 clientList 统一管理；
 *   3. 为该套接字绑定 disconnected / readyRead / error 三个信号；
 *   4. 显示客户端上线信息。
 *
 * 说明：newConnection 触发时套接字已处于连接完成状态，connected 信号不会再发出，
 *       因此连接成功信息直接在这里显示即可。
 */
void MainWindow::newconnection()
{
    // 可能一次到达多个连接，用循环全部取完
    while (tcpserver->hasPendingConnections()) {
        QTcpSocket *socket = tcpserver->nextPendingConnection(); // 取出刚建立的连接
        clientList.append(socket);                              // 加入列表统一管理

        // 绑定“断开连接”信号 → 从列表移除并释放
        connect(socket, &QTcpSocket::disconnected, this, &MainWindow::clientdisconnect);
        // 绑定“有数据可读”信号 → 读取并显示
        connect(socket, &QTcpSocket::readyRead,    this, &MainWindow::socketreaddata);
        // 绑定“出错”信号 → 显示错误信息（error 与 error() 重载，需 QOverload 指定）
        connect(socket,
                QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this,
                &MainWindow::socketError);

        // 显示客户端上线信息
        ui->dispMsg->append("********** 新客户端上线 **********");
        ui->dispMsg->append("客户端地址：" + socket->peerAddress().toString());
        ui->dispMsg->append("客户端端口：" + QString::number(socket->peerPort()));
        ui->dispMsg->append("当前在线客户端数：" + QString::number(clientList.size()));
    }
}

/**
 * @brief 客户端断开连接的处理槽（由 disconnected 信号驱动）
 *
 * 功能：
 *   1. 借助 sender() 定位断开连接的客户端套接字；
 *   2. 显示客户端下线提示；
 *   3. 从 clientList 中移除该套接字；
 *   4. 调用 deleteLater() 延迟删除，避免在信号处理过程中直接 delete 引发崩溃。
 */
void MainWindow::clientdisconnect()
{
    QTcpSocket *socket = currentSocket();   // 定位断开连接的客户端
    if (!socket) {
        return;                             // 无法定位来源，安全返回
    }

    ui->dispMsg->append("********** 客户端下线 **********");
    ui->dispMsg->append("客户端地址：" + socket->peerAddress().toString());
    ui->dispMsg->append("当前在线客户端数：" + QString::number(clientList.size() - 1));

    clientList.removeOne(socket);           // 从列表中移除
    socket->deleteLater();                  // 延迟删除，释放资源
}

/**
 * @brief 读取数据的处理槽（由 readyRead 信号驱动）
 *
 * 功能：借助 sender() 定位数据来源客户端，只要缓冲区中还能读出一整行
 *       （以换行符结尾），就循环读取并以 "[in] " 前缀显示到消息框。
 */
void MainWindow::socketreaddata()
{
    QTcpSocket *socket = currentSocket();   // 定位发送数据的客户端
    if (!socket) {
        return;                             // 无法定位来源，安全返回
    }

    // 循环按行读取，直到缓冲区中没有完整行可读为止
    while (socket->canReadLine()) {
        ui->dispMsg->append("[in] " + socket->readLine().trimmed());
    }
}

/**
 * @brief 套接字出错的处理槽（由 error 信号驱动）
 *
 * 功能：显示具体的错误原因，方便排查网络异常。
 *
 * @param error 套接字错误枚举值（此处统一显示错误字符串）
 */
void MainWindow::socketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    QTcpSocket *socket = currentSocket();
    if (socket) {
        ui->dispMsg->append("[错误] " + socket->errorString());
    } else {
        ui->dispMsg->append("[错误] " + tcpserver->errorString());
    }
}

/**
 * @brief “启动服务”按钮点击槽
 *
 * 功能：
 *   1. 读取下拉框中的 IP 和端口；
 *   2. 调用 listen() 开始监听；
 *   3. 监听失败时弹出错误提示并返回；
 *   4. 成功后显示监听地址/端口，并切换按钮状态。
 */
void MainWindow::on_start_btn_clicked()
{
    QString ip = ui->comboBoxIP->currentText();  // 获取下拉框中的 IP 地址
    quint16 port = ui->spinBoxPort->value();     // 获取端口输入框中的端口号

    QHostAddress address(ip);                    // 用 IP 字符串构造 QHostAddress

    // 开始监听；listen() 返回 false 表示监听失败（如端口被占用、IP 无效等）
    if (!tcpserver->listen(address, port)) {
        QMessageBox::critical(this, "监听失败", tcpserver->errorString());
        return;
    }

    // 在消息框显示监听信息
    ui->dispMsg->append("--------- 开始监听 ---------");
    ui->dispMsg->append("服务器地址：" + tcpserver->serverAddress().toString());
    ui->dispMsg->append("服务器端口：" + QString::number(tcpserver->serverPort()));

    // 切换按钮可用状态
    ui->start_btn->setEnabled(false);
    ui->stop_btn->setEnabled(true);
}

/**
 * @brief “停止服务”按钮点击槽
 *
 * 功能：
 *   1. 停止监听；
 *   2. 主动断开所有在线客户端；
 *   3. 切换按钮状态。
 */
void MainWindow::on_stop_btn_clicked()
{
    if (!tcpserver->isListening()) {
        return;                              // 未在监听，无需处理
    }

    tcpserver->close();                      // 停止监听

    // 主动断开所有在线客户端（每个客户端断开时会触发 clientdisconnect() 自行清理）
    for (QTcpSocket *socket : clientList) {
        if (socket->state() == QAbstractSocket::ConnectedState) {
            socket->disconnectFromHost();
        }
    }

    ui->dispMsg->append("--------- 已停止监听 ---------");
    ui->start_btn->setEnabled(true);         // 恢复“启动”按钮
    ui->stop_btn->setEnabled(false);         // 禁用“停止”按钮
}

/**
 * @brief “发送消息”按钮点击槽
 *
 * 功能：
 *   1. 先判断是否有在线客户端，没有则提示并返回；
 *   2. 读取输入框内容，空内容则不发送；
 *   3. 将消息广播给所有已连接的客户端。
 */
void MainWindow::on_send_btn_clicked()
{
    // 没有在线客户端时给出提示并返回
    if (clientList.isEmpty()) {
        ui->dispMsg->append("[提示] 当前没有已连接的客户端，无法发送消息");
        return;
    }

    QString strmsg = ui->inputMsg->text();  // 读取输入框内容
    if (strmsg.isEmpty()) {
        return;                             // 空内容不发送
    }

    ui->dispMsg->append("[out] " + strmsg); // 回显发送内容
    ui->inputMsg->clear();                  // 清空输入框

    QByteArray data = strmsg.toUtf8();      // 转为 UTF-8 字节流
    data.append("\n");                      // 末尾追加换行符，便于客户端按行读取

    // 广播给所有在线客户端
    for (QTcpSocket *socket : clientList) {
        if (socket->state() == QAbstractSocket::ConnectedState) {
            socket->write(data);
        }
    }
}

/**
 * @brief 窗口关闭事件处理
 *
 * 功能：
 *   1. 若服务器正在监听，则停止监听；
 *   2. 主动断开所有在线客户端；
 *   3. 接受关闭事件，使窗口正常关闭。
 *
 * @param event 关闭事件对象
 */
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (tcpserver->isListening()) {
        tcpserver->close();                 // 停止监听
    }

    // 主动断开所有在线客户端
    for (QTcpSocket *socket : clientList) {
        if (socket->state() == QAbstractSocket::ConnectedState) {
            socket->disconnectFromHost();
        }
    }

    event->accept();                        // 接受关闭事件，允许窗口正常关闭
}
