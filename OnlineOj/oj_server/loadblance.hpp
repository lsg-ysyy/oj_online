#pragma once
#include <iostream>
#include <string>
#include <vector>
#include <mutex>
#include <cassert>
#include <thread>
#include <atomic>
#include "../comm/Util.hpp"
#include "../comm/Logger.hpp"
namespace ns_loadblance
{
    using namespace ns_util;
    using namespace ns_log;
    // 先描述
    class Machine
    {
    public:
        Machine(const std::string& ip = "none", uint16_t port = -1, uint16_t load = 0) 
        : _ip(ip), _port(port), _load(load)
        {
        }

        // 因为atomic禁止拷贝，下方vector添加Machine或者扩容需要拷贝，我们这里实现移动构造和移动赋值,和atomic保持一致
        // m1 = std::move(m2)
        Machine(Machine&& other) : _ip(std::move(other._ip)), _port(other._port), _load(other._load.load(std::memory_order_relaxed))
        {

        }

        Machine& operator=(Machine&& other)
        {
            if(this != &other)
            {
                _ip = std::move(other._ip);
                _port  = other._port;
                _load.store(other._load.load(std::memory_order_relaxed));
            }
            return *this;
        }


        void SetIp(const std::string &ip) { _ip = ip; }
        std::string GetIp() { return _ip; } const
        void SetPort(uint16_t port) { _port = port; }
        uint16_t GetPort() { return _port; } const

        void SetLoad(uint32_t load) { _load.store(load, std::memory_order_relaxed);}
        uint64_t GetLoad() { return _load.load(std::memory_order_relaxed);}

        void InLoad()
        {
            _load.fetch_add(1, std::memory_order_relaxed);
        }
        void DeLoad()
        {
            _load.fetch_sub(1, std::memory_order_relaxed);
        }

        void InitLoad()
        {
            _load.store(0, std::memory_order_relaxed);
        }
        ~Machine() {}

    private:
        std::string _ip;
        uint16_t _port;
        std::atomic<uint32_t> _load; // 每一台主机的负载情况 // 取消使用锁，使用原子操作
        // 后面可以设计一下
        // 如果是远程
        // 一个异步线程，去和每一个机器保持TCP连接，查看其负载情况
    };

    // 负载均衡模块
    const static std::string confpath = "./conf/server_mathine.conf";
    class LoadBlance
    {
        bool Load(const std::string &path)
        {
            std::ifstream in(path);
            if (!in.is_open())
            {
                LOG(LogLevel::DEBUG) << "load: " << path << " fail";
                return false;
            }

            std::string line;
            while (std::getline(in, line))
            {
                std::vector<std::string> socket;
                BoostUtil::CuttingSubstrings(&socket, line, ": ");
                if (socket.size() != 2 )
                {
                    LOG(LogLevel::WARNING) << line << "切分失败,机器加载失败!";
                    continue;
                }
                std::string ip = socket[0];
                uint16_t port = std::atoi(socket[1].c_str());

                _online_machines.emplace_back(_machines.size());
                _machines.emplace_back(ip, port, 0); 
            }
            return true;
        }

    public:
        LoadBlance()
        {
            assert(Load(confpath));
            LOG(LogLevel::DEBUG) << "加载配置文件:" << confpath << "成功~";
        }

        void ShowId()
        {
            _mutex.lock();
            std::cout << "在线主机id: ";
            for (auto &e : _online_machines)
            {
                std::cout << e << " ";
            }

            std::cout << std::endl;

            std::cout << "离线主机id: ";
            for (auto &e : _offline_machines)
            {
                std::cout << e << " ";
            }
            std::cout << std::endl;
            _mutex.unlock();
        }
        

        // 这里负载就设计的很简单，我oj_server自已维护了一张机器的负载表
        // 其实，这里的设计做的并不好
        bool SmartChoice(int *id, Machine **m)
        {
            if (id == nullptr || m == nullptr)
                return false;

            {
                std::lock_guard<std::mutex> lock(_mutex);
                int size = _online_machines.size();
                if (size == 0)
                {
                    LOG(LogLevel::FATAL) << "所有后台编译主机都挂掉了，请运维赶紧检查";
                    return false;
                }

                *id = _online_machines[0]; // 选择第一台主机,注意不是id = 0;
                *m = &_machines[_online_machines[0]];
                uint32_t load_min = _machines[_online_machines[0]].GetLoad();
                for (int i = 1; i < size; i++)
                {
                    uint32_t load = _machines[_online_machines[i]].GetLoad();
                    if (load_min > load)
                    {
                        load_min = load;
                        *id = _online_machines[i];
                        *m = &_machines[_online_machines[i]];
                    }
                }
            }
            return true;
        }

        void OffMachine(int which)
        {
            _mutex.lock();
            for (auto iter = _online_machines.begin(); iter != _online_machines.end(); iter++)
            {
                if (*iter == which)
                {
                    _machines[which].InitLoad(); // bug , 在加入offline时，将负载清0，避免寄存器保存，load没有清0
                    _online_machines.erase(iter);
                    _offline_machines.push_back(which);
                    break;
                }
            }
            _mutex.unlock();
        }

        void OnlineMachine()
        {
            // 规定一下，当所有主机全部离线时，统一上线。
            // 优雅的写法~
            _online_machines.insert(_online_machines.end(), _offline_machines.begin(), _offline_machines.end());
            _offline_machines.erase(_offline_machines.begin(), _offline_machines.end());

            LOG(LogLevel::INFO) << "所有主机全部上线了~";
        }
        ~LoadBlance() {}

    private:
        std::vector<Machine> _machines;     // 负载均衡的机器
        std::vector<int> _online_machines;  // 用下标管理在线的机器
        std::vector<int> _offline_machines; // 用下标管理离线的机器
        std::mutex _mutex;                  // 保护 _machines
    };

}