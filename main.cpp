#include <filesystem>
#include <fstream>
#include <spiffing/spiffing.h>
#include <spiffing/label.h>
#include <spiffing/clearance.h>
#include <covent/http.h>
#include <covent/coroutine.h>
#include <event2/http.h>
#include <event2/buffer.h>
#include <nlohmann/json.hpp>

int main(int argc, char ** argv) {
    Spiffing::Site site;

    std::string_view path = argc > 1 ? argv[1] : "/etc/spifs";

    namespace fs = std::filesystem;

    std::map<std::string, std::shared_ptr<Spiffing::Spif>> spifs;

    for (const auto & entry : fs::directory_iterator(path)) {
        if (!entry.is_regular_file()) continue;
        std::ifstream ifs(entry.path());
        auto spif = site.load(ifs);
        spifs[spif->policy_id()] = spif;
    }

    covent::Loop main_loop;

    covent::http::Server server{8000, false};

    auto root = std::make_unique<covent::http::Endpoint>("/");

    root->add(std::make_unique<covent::http::Endpoint>("/spiffing/label/verify", [](evhttp_request * req) -> covent::task<int> {
        if (evhttp_request_get_command(req) == EVHTTP_REQ_POST) {
            auto * buf = evhttp_request_get_input_buffer(req);
            auto * data = evbuffer_pullup(buf, -1);
            auto len = evbuffer_get_length(buf);
            std::string label_str{reinterpret_cast<char *>(data), len};
            Spiffing::Label label{label_str, Spiffing::Format::ANY};
            auto & site = Spiffing::Site::site();
            auto code = HTTP_BADREQUEST;
            nlohmann::json json;
            if (site.spif(label.policy_id())->valid(label)) {
                code = HTTP_OK;
                json["policy_id"] = label.policy_id();
                json["display_marking"] = label.policy().displayMarking(label);
                json["policy_name"] = label.policy().name();
            }
            std::string jstr = json.dump();
            auto buf_out = evbuffer_new();
            evbuffer_add(buf_out, jstr.data(), jstr.size());
            evhttp_add_header(evhttp_request_get_output_headers(req), "Content-Type", "application/json");
            evhttp_send_reply(req, code, code == HTTP_OK ? "OK" : "Invalid label", buf_out);
            co_return code;
        }
        evhttp_send_reply(req, HTTP_BADMETHOD, "POST please", nullptr);
        co_return HTTP_BADMETHOD;
    }));

    root->add(std::make_unique<covent::http::Endpoint>("/spiffing/acdf", [](evhttp_request * req) -> covent::task<int> {
        if (evhttp_request_get_command(req) == EVHTTP_REQ_POST) {
            auto * buf = evhttp_request_get_input_buffer(req);
            auto * data = evbuffer_pullup(buf, -1);
            auto len = evbuffer_get_length(buf);
            std::string jstr_in{reinterpret_cast<char *>(data), len};
            auto json_in = nlohmann::json::parse(jstr_in);
            auto code = HTTP_OK;

            Spiffing::Label label{json_in["label"].get<std::string>(), Spiffing::Format::ANY};
            auto & site = Spiffing::Site::site();
            if (!site.spif(label.policy_id())->valid(label)) {
                throw std::runtime_error("Invalid label");
            }
            std::vector<std::unique_ptr<Spiffing::Clearance>> clearances;
            for (auto & clearance_json : json_in["clearances"]) {
                clearances.emplace_back(std::make_unique<Spiffing::Clearance>(clearance_json.get<std::string>(), Spiffing::Format::ANY));
            }
            bool ok = false;
            bool done = false;
            std::unique_ptr<Spiffing::Label> new_label;
            for (auto & clearance : clearances) {
                if (clearance->policy_id() == label.policy_id()) {
                    if (clearance->policy().acdf(label, *clearance)) {
                        ok = true;
                    }
                    done = true;
                    break;
                }
            }
            if (!done) {
                for (auto & clearance : clearances) {
                    try {
                        auto converted_label = label.encrypt(clearance->policy_id());
                        if (converted_label->policy().acdf(*converted_label, *clearance)) {
                            ok = true;
                            new_label = std::move(converted_label);
                        }
                        done = true;
                        break;
                    } catch (std::runtime_error &) { // NOSONAR
                        // Ignore.
                    }
                }
            }
            nlohmann::json json;
            json["pass"] = ok;
            json["evaluated"] = done;
            if (ok) {
                if (new_label) {
                    json["policy_id"] = new_label->policy_id();
                    json["policy_name"] = new_label->policy().name();
                    json["display_marking"] = new_label->policy().displayMarking(*new_label);
                    std::string output;
                    new_label->write(Spiffing::Format::NATO, output);
                    json["label"] = output;
                } else {
                    json["policy_id"] = label.policy_id();
                    json["policy_name"] = label.policy().name();
                    json["display_marking"] = label.policy().displayMarking(label);
                    std::string output;
                    label.write(Spiffing::Format::NATO, output);
                    json["label"] = output;
                }
            } else {
                code = HTTP_BADREQUEST;
            }
            std::string jstr = json.dump();
            auto buf_out = evbuffer_new();
            evbuffer_add(buf_out, jstr.data(), jstr.size());
            evhttp_add_header(evhttp_request_get_output_headers(req), "Content-Type", "application/json");
            evhttp_send_reply(req, code, code == HTTP_OK ? "OK" : "Invalid label", buf_out);
            co_return code;
        }
        evhttp_send_reply(req, HTTP_BADMETHOD, "POST please", nullptr);
        co_return HTTP_BADMETHOD;
    }));

    root->add(std::make_unique<covent::http::Endpoint>("/spiffing/policies", [&spifs](evhttp_request * req) -> covent::task<int> {
        if (evhttp_request_get_command(req) == EVHTTP_REQ_GET) {
            auto code = HTTP_OK;
            nlohmann::json json;
            json["policies"] = nlohmann::json::array();
            for (auto const & [policy_id, spif] : spifs) {
                nlohmann::json policy_json = {
                    {"policy_id", spif->policy_id()},
                        {"name", spif->name()}
                };
                json["policies"].push_back(policy_json);
            }
            std::string jstr = json.dump();
            auto buf = evbuffer_new();
            evbuffer_add(buf, jstr.data(), jstr.size());
            evhttp_add_header(evhttp_request_get_output_headers(req), "Content-Type", "application/json");
            evhttp_send_reply(req, code, code == HTTP_OK ? "OK" : "Error", buf);
            co_return code;
        }
        evhttp_send_reply(req, HTTP_BADMETHOD, "GET please", nullptr);
        co_return HTTP_BADMETHOD;
    }));

    server.add(std::move(root));

    main_loop.run();
}
