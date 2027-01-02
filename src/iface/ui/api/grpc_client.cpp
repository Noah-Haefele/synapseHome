#include <iostream>
#include <optional>
#include <grpcpp/grpcpp.h>
#include <google/protobuf/empty.pb.h>
#include <regex>
#include <string>
#include <vector>

#include "settings_api.grpc.pb.h"
#include "pref_api.grpc.pb.h"
#include "grpc_client.hpp"

// --- Settings Api ---
using synapsed::api::settings::System;
using synapsed::api::settings::Display;
using synapsed::api::settings::Audio;
using synapsed::api::settings::Ringtone;

// --- Preference Api ---
using synapsed::api::pref::PrefIconPaths;
using synapsed::api::pref::PrefCallIds;
using synapsed::api::pref::PrefShortNames;
using synapsed::api::pref::PrefModels;

// --- Display Api ---
using synapsed::api::display::DisplayWakeUp;

// --- Data Message ---
using ProtoDeviceData = synapsed::api::helper::DeviceData;
using ProtoSinkSourceData = synapsed::api::helper::SinkSourceData;
using ProtoRingtoneData = synapsed::api::helper::RingtoneData;

// --- Request Messages ---
// System Settings
using synapsed::api::settings::SetLocationIdRequest;
// Display Settings
using synapsed::api::settings::SetBrightnessRequest;
using synapsed::api::settings::SetDisplayTimeRequest;
// Audio Settings
using synapsed::api::settings::SetSinkSourceRequest;
// Ringtone Settings
using synapsed::api::settings::SetRingtoneIdRequest;
// Pref Ids
using synapsed::api::pref::SetPrefCallIdRequest;
using synapsed::api::pref::GetPrefCallIdRequest;

// --- Reply Messages ---
// System Settings
using synapsed::api::settings::GetAllDevicesReply;
using synapsed::api::settings::GetLocationIdReply;
using synapsed::api::settings::GetIpAddressReply;
// Display Settings
using synapsed::api::settings::GetBrightnessReply;
using synapsed::api::settings::GetDisplayTimeReply;
// Audio Settings
using synapsed::api::settings::GetSinkModelReply;
using synapsed::api::settings::GetSourceModelReply;
using synapsed::api::settings::GetDefaultSinkIdReply;
using synapsed::api::settings::GetDefaultSourceIdReply;
// Ringtone Settings
using synapsed::api::settings::GetRingtoneModelReply;
using synapsed::api::settings::GetRingtoneIdReply;
// Pref Paths
using synapsed::api::pref::GetPref1IconPathReply;
using synapsed::api::pref::GetPref2IconPathReply;
using synapsed::api::pref::GetPref3IconPathReply;
// Pref Ids
using synapsed::api::pref::GetPrefCallIdReply;
// Pref short Labels
using synapsed::api::pref::GetPref1ShortNameReply;
using synapsed::api::pref::GetPref2ShortNameReply;
using synapsed::api::pref::GetPref3ShortNameReply;
// Pref Models
using synapsed::api::pref::GetPrefModelReply;

Client::Client(std::shared_ptr<grpc::ChannelInterface> channel,
               const std::string& db)
    : system_stub_(System::NewStub(channel)),
      display_stub_(Display::NewStub(channel)),
      audio_stub_(Audio::NewStub(channel)),
      ringtone_stub_(Ringtone::NewStub(channel)),
      pref_icon_paths_stub_(PrefIconPaths::NewStub(channel)),
      pref_call_ids_stub_(PrefCallIds::NewStub(channel)),
      pref_short_names_stub_(PrefShortNames::NewStub(channel)),
      pref_models_stub_(PrefModels::NewStub(channel)),
      display_wake_up_stub_(DisplayWakeUp::NewStub(channel))
{
}

// --- System Settings ---

std::optional<std::vector<ProtoDeviceData>> Client::get_all_devices() {
    google::protobuf::Empty request;
    GetAllDevicesReply reply;
    grpc::ClientContext context;

    grpc::Status status = system_stub_->GetAllDevices(&context, request, &reply);
    if (status.ok()) {
        // Convert repeatedfield of grpc into vec
        return std::vector<ProtoDeviceData>(reply.devices().begin(), reply.devices().end());
    }
    return std::nullopt;
}

std::optional<int> Client::get_location_id() {
    google::protobuf::Empty request;
    GetLocationIdReply reply;
    grpc::ClientContext context;

    grpc::Status status = system_stub_->GetLocationId(&context, request, &reply);
    if (status.ok()) {
        return reply.device_id();
    }
    return std::nullopt;
}

std::optional<int> Client::get_pref_call_id(int num) {
    GetPrefCallIdRequest request;
    request.set_num(num);
    GetPrefCallIdReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_call_ids_stub_->GetPrefCallId(&context, request, &reply);
    if (status.ok()) {
        return reply.device_id();
    }
    return std::nullopt;
}

std::optional<std::vector<ProtoDeviceData>> Client::get_pref_model() {
    google::protobuf::Empty request;
    GetPrefModelReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_models_stub_->GetPrefModel(&context, request, &reply);
    if (status.ok()) {
        // Convert repeatedfield of grpc into vec
        return std::vector<ProtoDeviceData>(reply.devices().begin(), reply.devices().end());
    }
    return std::nullopt;
}

std::optional<std::string> Client::get_ip_address() const
{
    google::protobuf::Empty request;
    GetIpAddressReply reply;
    grpc::ClientContext context;

    grpc::Status status = system_stub_->GetIpAddress(&context, request, &reply);
    if (status.ok()) {
        return reply.ip_address();
    }
    return std::nullopt;
}

void Client::set_location_id(int device_id) {
    SetLocationIdRequest request;
    request.set_device_id(device_id);

    google::protobuf::Empty reply;
    grpc::ClientContext context;

    grpc::Status status = system_stub_->SetLocationId(&context, request, &reply);
}

void Client::set_pref_call_id(int num, int device_id) {
    SetPrefCallIdRequest request;
    request.set_num(num);
    request.set_device_id(device_id);

    google::protobuf::Empty reply;
    grpc::ClientContext context;

    grpc::Status status = pref_call_ids_stub_->SetPrefCallId(&context, request, &reply);
}

// --- Display Settings ---

std::optional<int> Client::get_brightness() {
    google::protobuf::Empty request;
    GetBrightnessReply reply;
    grpc::ClientContext context;

    grpc::Status status = display_stub_->GetBrightness(&context, request, &reply);
    if (status.ok()) {
        return reply.val();
    }
    return std::nullopt;
}

std::optional<int> Client::get_display_time() {
    google::protobuf::Empty request;
    GetDisplayTimeReply reply;
    grpc::ClientContext context;

    grpc::Status status = display_stub_->GetDisplayTime(&context, request, &reply);
    if (status.ok()) {
        return reply.val();
    }
    return std::nullopt;
}

void Client::set_brightness(int val) {
    SetBrightnessRequest request;
    request.set_val(val);

    google::protobuf::Empty reply;
    grpc::ClientContext context;

    grpc::Status status = display_stub_->SetBrightness(&context, request, &reply);
}

void Client::set_display_time(int val) {
    SetDisplayTimeRequest request;
    request.set_val(val);

    google::protobuf::Empty reply;
    grpc::ClientContext context;

    grpc::Status status = display_stub_->SetDisplayTime(&context, request, &reply);
}

// --- Audio Settings ---

std::optional<std::vector<ProtoSinkSourceData>> Client::get_sink_model() const
{
    google::protobuf::Empty request;
    GetSinkModelReply reply;
    grpc::ClientContext context;

    grpc::Status status = audio_stub_->GetSinkModel(&context, request, &reply);
    if (status.ok()) {
        return std::vector<ProtoSinkSourceData>(
            reply.sinks().begin(),
            reply.sinks().end()
        );
    }
    return std::nullopt;
}

std::optional<std::vector<ProtoSinkSourceData>> Client::get_source_model() const
{
    google::protobuf::Empty request;
    GetSourceModelReply reply;
    grpc::ClientContext context;

    grpc::Status status = audio_stub_->GetSourceModel(&context, request, &reply);
    if (status.ok()) {
        return std::vector<ProtoSinkSourceData>(
            reply.sources().begin(),
            reply.sources().end()
        );
    }
    return std::nullopt;
}

std::optional<int> Client::get_default_sink_id() const
{
    google::protobuf::Empty request;
    GetDefaultSinkIdReply reply;
    grpc::ClientContext context;

    grpc::Status status = audio_stub_->GetDefaultSinkId(&context, request, &reply);
    if (status.ok()) {
        return reply.id();
    }
    return std::nullopt;
}


std::optional<int> Client::get_default_source_id() const
{
    google::protobuf::Empty request;
    GetDefaultSourceIdReply reply;
    grpc::ClientContext context;

    grpc::Status status = audio_stub_->GetDefaultSourceId(&context, request, &reply);
    if (status.ok()) {
        return reply.id();
    }
    return std::nullopt;
}

void Client::set_sink_source(int id)
{
    SetSinkSourceRequest request;
    request.set_id(id);

    google::protobuf::Empty reply;
    grpc::ClientContext context;

    grpc::Status status = audio_stub_->SetSinkSource(&context, request, &reply);
}

// --- Ringtone Settings ---

std::optional<std::vector<ProtoRingtoneData>> Client::get_ringtone_model() const
{
    google::protobuf::Empty request;
    GetRingtoneModelReply reply;
    grpc::ClientContext context;

    grpc::Status status = ringtone_stub_->GetRingtoneModel(&context, request, &reply);
    if (status.ok()) {
        return std::vector<ProtoRingtoneData>(
            reply.ringtones().begin(),
            reply.ringtones().end()
        );
    }
    return std::nullopt;
}

std::optional<int> Client::get_ringtone_id() const
{
    google::protobuf::Empty request;
    GetRingtoneIdReply reply;
    grpc::ClientContext context;

    grpc::Status status = ringtone_stub_->GetRingtoneId(&context, request, &reply);
    if (status.ok()) {
        return reply.id();
    }
    return std::nullopt;
}

void Client::refresh_ringtones() const
{
    google::protobuf::Empty request;
    google::protobuf::Empty reply;
    grpc::ClientContext context;

    grpc::Status status = ringtone_stub_->RefreshRingtones(&context, request, &reply);

    if (!status.ok()) {
        std::cerr << "RefreshRingtones gRPC error: " << status.error_message() << std::endl;
    }
}

void Client::set_ringtone_id(int id)
{
    SetRingtoneIdRequest request;
    request.set_id(id);

    google::protobuf::Empty reply;
    grpc::ClientContext context;

    grpc::Status status = ringtone_stub_->SetRingtoneId(&context, request, &reply);

    if (!status.ok()) {
        std::cerr << "SetRingtoneId gRPC error: " << status.error_message() << std::endl;
    }
}

// --- Control Grid ---

std::optional<std::string> Client::get_pref1_icon_path() {
    google::protobuf::Empty request;
    GetPref1IconPathReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_icon_paths_stub_->GetPref1IconPath(&context, request, &reply);
    if (status.ok()) {
        return reply.path();
    }
    return std::nullopt;
}

std::optional<std::string> Client::get_pref2_icon_path() {
    google::protobuf::Empty request;
    GetPref2IconPathReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_icon_paths_stub_->GetPref2IconPath(&context, request, &reply);
    if (status.ok()) {
        return reply.path();
    }
    return std::nullopt;
}

std::optional<std::string> Client::get_pref3_icon_path() {
    google::protobuf::Empty request;
    GetPref3IconPathReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_icon_paths_stub_->GetPref3IconPath(&context, request, &reply);
    if (status.ok()) {
        return reply.path();
    }
    return std::nullopt;
}

std::optional<std::string> Client::get_pref1_short_name() {
    google::protobuf::Empty request;
    GetPref1ShortNameReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_short_names_stub_->GetPref1ShortName(&context, request, &reply);
    if (status.ok()) {
        return reply.name();
    }
    return std::nullopt;
}

std::optional<std::string> Client::get_pref2_short_name() {
    google::protobuf::Empty request;
    GetPref2ShortNameReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_short_names_stub_->GetPref2ShortName(&context, request, &reply);
    if (status.ok()) {
        return reply.name();
    }
    return std::nullopt;
}

std::optional<std::string> Client::get_pref3_short_name() {
    google::protobuf::Empty request;
    GetPref3ShortNameReply reply;
    grpc::ClientContext context;

    grpc::Status status = pref_short_names_stub_->GetPref3ShortName(&context, request, &reply);
    if (status.ok()) {
        return reply.name();
    }
    return std::nullopt;
}

/// Display Wake-Up call
bool Client::displayClicked()
{
    google::protobuf::Empty request;
    synapsed::api::display::ClickedReply reply;
    grpc::ClientContext context;

    grpc::Status status = display_wake_up_stub_->Clicked(&context, request, &reply);
    if (!status.ok()) {
        std::cerr << "displayClicked gRPC error: " << status.error_message() << std::endl;
        return false;
    }

    return reply.display_was_asleep();
}
