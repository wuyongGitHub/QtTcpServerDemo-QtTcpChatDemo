#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QCloseEvent>   // 窗口关闭事件
#include <QTcpSocket>    // TCP 客户端套接字，用于连接服务器并收发数据
#include <QHostAddress>  // IP 地址封装类
#include <QHostInfo>     // 主机信息查询类（获取本机主机名/IP）

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

/**
 * @brief TCP 客户端主窗口类
 *
 * 该窗口实现了一个简易的 TCP 客户端：
 *   - 指定服务器 IP 和端口后发起连接；
 *   - 连接 / 断开 / 收发文本消息；
 *   - 实时显示连接状态与收发内容。
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);  // 构造函数
    ~MainWindow();                                   // 析构函数

private:
    Ui::MainWindow *ui;         // 界面对象指针（由 uic 自动生成）
    QTcpSocket *tcpclient;      // TCP 客户端套接字，负责与服务器通信

    /**
     * @brief 获取本机第一个 IPv4 地址
     * @return 本机 IPv4 地址字符串；未找到时返回空字符串
     */
    QString getlocalip();

    /**
     * @brief 根据当前连接状态统一刷新“连接/断开”按钮的可用状态
     * 已连接时禁用“连接”按钮、启用“断开”按钮；反之则相反。
     */
    void updateConnectState();

protected:
    /**
     * @brief 重写窗口关闭事件：关闭前主动断开连接，释放网络资源
     * @param event 关闭事件对象
     */
    void closeEvent(QCloseEvent *event) override;

private slots:
    /* 界面按钮槽（通过 connectSlotsByName 自动绑定，命名须为 on_<控件名>_<信号名>） */
    void on_ConnectBtn_clicked();      // “连接服务器”按钮
    void on_DisconnectBtn_clicked();   // “断开服务器”按钮
    void on_sendMsgbtn_clicked();      // “发送消息”按钮（也绑定输入框回车）

    /* 套接字信号槽 */
    void onConnected();    // 连接成功
    void onDisconnected(); // 连接断开
    void onReadyRead();    // 有数据可读
    void onSocketError(QAbstractSocket::SocketError error); // 连接出错
};

#endif // MAINWINDOW_H
