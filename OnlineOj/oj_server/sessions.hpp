/*这个文件是管理用户会话的，对于同一个ip，能够是同一个uuid*/
#include <mutex>
#include <unordered_map>

class Session
{
public:
    std::mutex mtx;

    bool is_exists(const std::string& ip){
        return ip_to_sid.count(ip) > 0;
    }

    void push(const std::string& ip, const std::string& uuid){
        ip_to_sid.emplace(ip, uuid);
    }

    std::string uuid(const std::string& ip){
        if(!is_exists(ip)) return "";
        return ip_to_sid[ip];
    }
private:
    std::unordered_map<std::string, std::string> ip_to_sid;
};
