#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "core/json.hpp"

namespace {

using rexapis::ErrorCode;
using rexapis::Json;

TEST(CoreJson, ParseObject) {
    auto j = Json::Parse(R"({"job_id": "abc", "count": 3, "ok": true})");
    ASSERT_TRUE(j.ok());
    ASSERT_TRUE(j->IsObject());
    ASSERT_EQ("abc", *j->GetString("job_id"));
    ASSERT_EQ(3, *j->GetInt("count"));
    ASSERT_TRUE(*j->Get("ok")->AsBool());
    ASSERT_TRUE(j->Has("job_id"));
    ASSERT_FALSE(j->Has("none"));
}

TEST(CoreJson, ParseInvalidText) {
    auto j = Json::Parse("{invalid");
    ASSERT_FALSE(j.ok());
    ASSERT_EQ(ErrorCode::kInvalidJson, j.error().code);
}

TEST(CoreJson, ParseEmptyText) {
    auto j = Json::Parse("");
    ASSERT_FALSE(j.ok());
    ASSERT_EQ(ErrorCode::kInvalidJson, j.error().code);
}

TEST(CoreJson, MissingKeyNamesKey) {
    auto j = Json::Parse(R"({"a": 1})");
    auto v = j->GetString("job_id");
    ASSERT_FALSE(v.ok());
    ASSERT_EQ(ErrorCode::kInvalidJson, v.error().code);
    ASSERT_NE(std::string::npos, v.error().message.find("'job_id'"));
}

TEST(CoreJson, TypeMismatchNamesKey) {
    auto j = Json::Parse(R"({"job_id": 123})");
    auto s = j->GetString("job_id");
    ASSERT_FALSE(s.ok());
    ASSERT_NE(std::string::npos, s.error().message.find("'job_id'"));
    auto i = Json::Parse(R"({"n": "x"})")->GetInt("n");
    ASSERT_FALSE(i.ok());
}

TEST(CoreJson, GetOnNonObject) {
    auto j = Json::Parse("[1, 2]");
    ASSERT_FALSE(j->Has("a"));
    ASSERT_FALSE(j->Get("a").ok());
}

TEST(CoreJson, NestedAndArray) {
    auto j = Json::Parse(R"({"jobs": [{"job_state": ["RUNNING"]}]})");
    auto jobs = j->Get("jobs");
    ASSERT_TRUE(jobs.ok());
    ASSERT_TRUE(jobs->IsArray());
    ASSERT_EQ(1u, jobs->Size());
    auto state = jobs->At(0)->Get("job_state")->At(0)->AsString();
    ASSERT_EQ("RUNNING", *state);
    ASSERT_FALSE(jobs->At(1).ok());
}

TEST(CoreJson, BuildAndDump) {
    Json env = Json::Array();
    env.PushBack(Json::String("PATH=/usr/bin"));
    Json job = Json::Object();
    job.Set("name", "REX").Set("shots", static_cast<std::int64_t>(10)).Set("environment", env);
    Json root = Json::Object();
    root.Set("job", job);
    ASSERT_EQ(R"({"job":{"environment":["PATH=/usr/bin"],"name":"REX","shots":10}})", root.Dump());
}

TEST(CoreJson, EraseAndMoveSubtree) {
    auto j = Json::Parse(R"({"job_info": {"program": ["q1", "q2"]}, "shots": 5})");
    Json program = Json::Object();
    program.Set("program", *j->Get("job_info")->Get("program"));
    ASSERT_TRUE(j->Erase("job_info"));
    ASSERT_FALSE(j->Erase("job_info"));
    ASSERT_EQ(R"({"program":["q1","q2"]})", program.Dump());
    ASSERT_EQ(R"({"shots":5})", j->Dump());
}

TEST(CoreJson, CopyIsIndependent) {
    Json a = Json::Object();
    a.Set("k", "v1");
    Json b = a;
    b.Set("k", "v2");
    ASSERT_EQ("v1", *a.GetString("k"));
    ASSERT_EQ("v2", *b.GetString("k"));
}

TEST(CoreJson, ScalarAccessMismatch) {
    ASSERT_FALSE(Json::Int(1).AsString().ok());
    ASSERT_FALSE(Json::String("1").AsInt().ok());
    ASSERT_FALSE(Json::Int(1).AsBool().ok());
    ASSERT_TRUE(Json().IsNull());
    ASSERT_EQ(0u, Json::Int(1).Size());
}

TEST(CoreJson, Keys) {
    auto object = Json::Parse(R"({"b":1,"a":{"c":2}})");
    ASSERT_TRUE(object.ok());
    ASSERT_EQ((std::vector<std::string>{"a", "b"}), object->Keys());
    ASSERT_TRUE(Json::Object().Keys().empty());
    ASSERT_TRUE(Json::Array().Keys().empty());
    ASSERT_TRUE(Json::String("a").Keys().empty());
    ASSERT_TRUE(Json().Keys().empty());
}

}  // namespace
