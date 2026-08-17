#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QCloseEvent>   // 窗口关闭事件
#include <QTcpServer>    // TCP 服务器，用于监听端口并接受客户端连接
#include <QTcpSocket>    // TCP 通讯套接字，用于与单个客户端收发数据
#include <QHostAddress>  // IP 地址封装类
#include <QHostInfo>     // 主机信息查询类（获取本机主机名/IP）
#include <QList>         // 动态列表，用于管理多个客户端套接字

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

/**
 * @brief TCP 服务器主窗口类
 *
 * 该窗口实现了一个简易的 TCP 服务器：
 *   - 监听指定 IP 和端口；
 *   - 支持多个客户端同时连接（每个连接对应一个 QTcpSocket，统一管理）；
 *   - 接收并显示客户端发来的消息；
 *   - 将服务器消息广播给所有已连接的客户端；
 *   - 实时显示客户端的上线 / 下线信息。
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr); // 构造函数
    ~MainWindow();                                  // 析构函数

private:
    Ui::MainWindow *ui;             // 界面对象指针（由 uic 自动生成）
    QTcpServer *tcpserver;          // TCP 服务器，负责监听并接受连接
    QList<QTcpSocket*> clientList;  // 已连接的客户端套接字列表（支持多客户端）

    /**
     * @brief 获取本机第一个 IPv4 地址
     * @return 本机 IPv4 地址字符串；未找到时返回空字符串
     */
    QString GetLocalIpAddress();

    /**
     * @brief 从 QObject::sender() 中取出触发当前槽函数的套接字
     *
     * 由于多个客户端套接字共用同一组槽函数（disconnected / readyRead / error），
     * 需要借助 sender() 判断究竟是哪个客户端触发了本次信号。
     *
     * @return 触发信号的客户端套接字指针；类型不匹配时返回 nullptr
     */
    QTcpSocket *currentSocket();

protected:
    /**
     * @brief 重写窗口关闭事件：关闭前停止监听并断开所有客户端
     * @param event 关闭事件对象
     */
    void closeEvent(QCloseEvent *event) override;

private slots:
    /* 套接字 / 服务器信号槽 */
    void newconnection();   // 接受新客户端连接
    void clientdisconnect();// 客户端断开连接
    void socketreaddata();  // 读取客户端发来的数据
    void socketError(QAbstractSocket::SocketError error); // 套接字出错

    /* 界面按钮槽（通过 connectSlotsByName 自动绑定） */
    void on_start_btn_clicked(); // “启动服务”按钮
    void on_stop_btn_clicked();  // “停止服务”按钮
    void on_send_btn_clicked();  // “发送消息”按钮
};

#endif // MAINWINDOW_H
