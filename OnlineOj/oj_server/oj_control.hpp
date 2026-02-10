#pragma once
#include <iostream>
#include <mutex>
#include <iostream>
#include <cassert>
#include <functional>
#include <algorithm>
#include "oj_model2.hpp"
#include "oj_view.hpp"
#include "../comm/Logger.hpp"
#include "../comm/httplib.h"
#include "loadblance.hpp"
#include "../comm/Request.hpp"
#include "../comm/Response.hpp"
namespace ns_control
{
    using namespace ns_model;
    using namespace ns_view;
    using namespace ns_log;
    using namespace ns_loadblance;
    using namespace httplib;
    
    class Control
    {
    public:
        Control()
        {
        }
        ~Control() {}

    public:
        // 让所有主机全部上线
        void RecoverMachine()
        {
            _load_blance.OnlineMachine();
        }
        // 将allquestions的网页转换为string
        bool AllQuestions(std::string *out)
        {
            if (out == nullptr)
                return false;

            std::vector<Question> all;
            if (!_model.GetAllQuestions(&all))
            {
                LOG(LogLevel::WARNING) << "获取所有题目失败";
                return false;
            }
            // 对获取上来的vector题目编号进行排序,从小到大
            sort(all.begin(), all.end(), [](const Question& q1, const Question& q2){
                return stoi(q1.number) < stoi(q2.number);
            });
            _view.ViewAllQuestions(all, out);
            return true;
        }

        // 将指定题目的网页转换为string
        bool OneQuestion(const std::string &number, std::string *out)
        {
            if (out == nullptr || number.empty())
                return false;

            Question q;
            if (!_model.GetOneQuestion(number, &q))
            {
                LOG(LogLevel::WARNING) << "获取指定: " << number << " 题目失败";
                return false;
            }
            _view.ViewOneQuestion(q, out);
            return true;
        }

        // code: #include<>...
        // input: ...
        void Judge(const std::string &number, const std::string &in_json, std::string *out_json)
        {
            // 0.获取题目信息
            Question q;
            _model.GetOneQuestion(number, &q);
            // 1. 构建请求
            ns_request::Request requset;
           
            requset.DeSerialize(in_json);
            // 拼接上题目的属性
            requset.cpu_limit = q.cpu_limit;
            requset.mem_limit = q.mem_limit;
            requset.code += "\n";
            requset.code += q.tail;
           
            std::string compile_string = requset.Serialize();
            // 3. 选择负载最低的主机
            std::string result;
            while (true)
            {
                int id = 0;
                Machine *m; // 获取到主机--下方修改他的负载
                if (!_load_blance.SmartChoice(&id, &m)) // 这说明所有主机都挂掉了
                {
                    break; // 所有主机挂掉了。里面有日志信息
                }

                // 4.构造客户端，访问编译服务器
                Client client(m->GetIp(), m->GetPort());
                m->InLoad(); // 增加负载
                auto ret = client.Post("/compile_run", compile_string, "application=json; charset=utf-8"); // 这样实现解耦
                if (ret)
                {
                    LOG(LogLevel::INFO) << "选择主机,id[" << id << "] ip[" << m->GetIp() << "] port[" \
                    << m->GetPort() << "] success, 当前主机负载: " << m->GetLoad();
                    if (ret->status == 200)
                    {
                        // 请求成功,并且访问服务器正常
                        m->DeLoad();
                        *out_json = ret->body;
                        LOG(LogLevel::INFO) << "请求编译和运行服务成功..." << "\n";
                        break;
                    }
                    m->DeLoad();
                }
                else
                {
                    // 请求失败,当前主机挂了
                    LOG(LogLevel::ERROR) << " 当前请求的主机id: " << id << " 详情: " \
                    << m->GetIp() << ":" << m->GetPort() << " 主机负载: " << m->GetLoad() << " 可能已经离线,后台继续负载均衡选择编译主机" << "\n";
                    
                    m->DeLoad();
                    _load_blance.OffMachine(id);
                    _load_blance.ShowId(); // for debug
                }
            }
        }
       bool GetRawQuestion(const std::string& number, Question* q){
            return _model.GetOneQuestion(number, q);
       }
    private:
        Model _model;
        View _view;
        LoadBlance _load_blance;
       
    };
}