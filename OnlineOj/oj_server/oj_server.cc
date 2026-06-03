#include <signal.h>
#include <uuid/uuid.h> // 需要包含头文件
#include "../comm/httplib.h"
#include "oj_model2.hpp"
#include "oj_control.hpp"
#include "sessions.hpp"

using namespace httplib;
using namespace ns_model;
using namespace ns_control;

static Control *ctl_ptr = nullptr;
void Recover(int signo)
{
    ctl_ptr->RecoverMachine();
}
int main()
{
    signal(SIGQUIT, Recover);
    EnableConsoleLogStrategy();
    // Model mod;
    // mod.ShowQuestions();

    // 0.启动服务器
    Server svr;
    Control ctl;
    ctl_ptr = &ctl;
    std::unique_ptr<Session> session = std::make_unique<Session>();
    // 1.获取所有题目在线列表
    svr.Get("/all_questions", [&ctl](const Request &req, Response &resp)
            {
        std::string html;
        ctl.AllQuestions(&html);
        resp.set_content(html , "text/html; charset=utf-8"); });
    // 3.获取指定题目信息
    svr.Get(R"(/question/(\d+))", [&ctl](const Request &req, Response &resp)
            {
        std::string number = req.matches[1];
        std::string html;
        ctl.OneQuestion(number, &html);
        resp.set_content(html , "text/html; charset=utf-8"); });
    // 4.能够判题指定题目
    svr.Post(R"(/judge/(\d+))", [&ctl](const Request &req, Response &resp)
             {
        std::string number = req.matches[1];
        std::string out_json; 
        ctl.Judge(number, req.body, &out_json); // req.body = 前端用户通过ajax传来的code--里面有code和input
        resp.set_content(out_json, "application=json; charset=utf-8"); });

    // 5. 新增：专供 AI 调用的数据接口
    svr.Get(R"(/api/ai_context/(\d+))", [&ctl](const Request &req, Response &resp)
            {
    std::string number = req.matches[1];
    Question q;
    
    if(ctl.GetRawQuestion(number, &q)) {
        // 使用 jsoncpp 构建对象
        Json::Value root;
        root["number"] = q.number;
        root["title"] = q.title;
        root["dest"] = q.dest;      // 描述里的换行符 jsoncpp 会自动转义
        root["header"] = q.header;  // 模板里的特殊字符也会自动处理

        // 将对象序列化为字符串
        Json::StreamWriterBuilder builder;
        builder["emitUTF8"] = true; // 关键：允许直接输出中文
        std::string json_res = Json::writeString(builder, root);

        resp.set_content(json_res, "application/json; charset=utf-8");
    } else {
        resp.status = 404;
        resp.set_content("{\"error\":\"question not found\"}", "application/json");
    } });

    // 6. 生成唯一会话标识接口
    // uuid保存在哪？这样设计其实是不合理的，可以保存在Redis中
    svr.Get("/api/get_sid", [&](const Request &req, Response &resp)
        {
            std::string client_ip = req.remote_addr;
            std::string final_sid;

            {
                std::lock_guard<std::mutex> lock(session->mtx);
                if (session->is_exists(client_ip))
                {
                    // 命中缓存
                    final_sid = session->uuid(client_ip);
                }
                else
                {
                    // 生成新 UUID
                    uuid_t uu;
                    uuid_generate(uu);
                    char uuid_str[37];
                    uuid_unparse(uu, uuid_str);
                    final_sid = uuid_str;

                    // 存入缓存
                    session->push(client_ip, final_sid);
                }
            }

            Json::Value root;
            root["status"] = 0;
            root["ip"] = client_ip;
            root["sid"] = final_sid;

            Json::StreamWriterBuilder builder;
            std::string json_res = Json::writeString(builder, root); // 将 JSON 对象转为字符串
    
            // 必须调用 set_content 才能把数据发给前端
            resp.set_content(json_res, "application/json; charset=utf-8"); 
            // ------------------
        });

    svr.set_base_dir("./wwwroot");
    svr.listen("0.0.0.0", 8080);
    return 0;
}