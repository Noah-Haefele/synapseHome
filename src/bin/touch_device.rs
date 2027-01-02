use std::{
    net::SocketAddr,
    sync::{Arc, Mutex},
    thread,
};
use tonic::transport::Server;

// --- gRPC services ---
use synapsed::core::api::proto;
use proto::synapsed::api::{
    call::{
        call_actions_server::CallActionsServer, call_helpers_server::CallHelpersServer,
        call_signals_server::CallSignalsServer,
    },
    pref::{
        pref_call_ids_server::PrefCallIdsServer, pref_icon_paths_server::PrefIconPathsServer,
        pref_models_server::PrefModelsServer, pref_short_names_server::PrefShortNamesServer,
    },
    settings::{
        audio_server::AudioServer, display_server::DisplayServer, ringtone_server::RingtoneServer,
        system_server::SystemServer,
    },
    display::display_wake_up_server::DisplayWakeUpServer,
};

// --- gRPC servers ---
use synapsed::core::api::{
    audio_settings_service::AudioSettingsService, call_actions_service::CallActionsService,
    call_helpers_service::CallHelpersService, call_signals_service::CallSignalsService,
    display_settings_service::DisplaySettingsService, pref_call_ids_service::PrefCallIdsService,
    pref_icon_paths_service::PrefIconPathsService, pref_model_service::PrefModelService,
    pref_short_names_service::PrefShortNamesService, display_wake_up_service::DisplayWakeUpService,
    ringtone_settings_service::RingtoneSettingsService,
    system_settings_service::SystemSettingsService,
};

// --- Core ---
use synapsed::core::{
    act::{
        audio::{aec::AecHandler, audio::AudioHandler, audio_devices_handler::AudioDevicesHandler},
        call::{
            call_handler::CallHandler, call_mqtt_event_handler::CallEventHandler,
            call_setup::CallSetup,
        },
        commands_handler::CommandsHandler,
    },
    display::display_manager::DisplayManager,
    state::{devices::DeviceManager, ringtone::RingtoneManager},
};

// --- Linux ---
use synapsed::platform::linux::display_controller::DspCtrl;

// --- Networking ---
use synapsed::networking::{
    audio::{receiver::AudioReceiver, sender::AudioSender},
    mqtt::{mqtt_config::MqttConfig, mqtt_handler::MqttHandler},
    net_iface::NetIface,
};

#[tokio::main]
async fn main() -> Result<(), Box<dyn std::error::Error>> {
    let (event_sender, event_receiver) = std::sync::mpsc::channel();

    // --- Initialize components ---

    let aec_handler = Arc::new(Mutex::new(AecHandler::new()?));

    let audio_receiver = AudioReceiver::new("0.0.0.0", 5000)?;
    let audio_sender = AudioSender::new("0.0.0.0", 0)?;
    let audio_handler = AudioHandler::new(audio_receiver, audio_sender, aec_handler)?;
    let audio_devices_handler = Mutex::new(AudioDevicesHandler::new()?);

    let net_iface = Arc::new(Mutex::new(NetIface::new()));

    let mqtt_config = MqttConfig::new()?;
    let mqtt_handler = Arc::new(Mutex::new(MqttHandler::new(mqtt_config, event_sender)?));

    let device_manager = Arc::new(Mutex::new(DeviceManager::new()?));
    let ringtone_manager = Arc::new(Mutex::new(RingtoneManager::new()?));

    let display_controller = DspCtrl::new();
    let display_manager = Arc::new(Mutex::new(DisplayManager::new(display_controller)?));

    let location_id = {
        let device_manager = device_manager
            .lock()
            .map_err(|_| "Failed to lock DeviceManager")?;

        device_manager.get_location_id()
    };

    let call_setup = Mutex::new(CallSetup::new(Arc::clone(&mqtt_handler), location_id)?);

    let commands_handler = CommandsHandler::new(Arc::clone(&mqtt_handler));

    // --- Initialize gRPC services ---
    let system_settings_service = SystemSettingsService::new(
        Arc::clone(&device_manager),
        call_setup,
        Arc::clone(&net_iface),
    );
    let display_wake_up_service = DisplayWakeUpService::new(Arc::clone(&display_manager));
    let display_settings_service = DisplaySettingsService::new(Arc::clone(&display_manager));
    let audio_settings_service = AudioSettingsService::new(audio_devices_handler);
    let ringtone_service = RingtoneSettingsService::new(Arc::clone(&ringtone_manager));
    let pref_call_ids_service = PrefCallIdsService::new(Arc::clone(&device_manager));
    let pref_model_service = PrefModelService::new(Arc::clone(&device_manager));
    let pref_icon_paths_service = PrefIconPathsService::new(Arc::clone(&device_manager));
    let pref_short_names_service = PrefShortNamesService::new(Arc::clone(&device_manager));
    //let call_signals_service = CallSignalsService::new(Arc::clone(&display_manager));
    let call_signals_service = CallSignalsService::new(display_manager);
    // Important:
    // CallHandler must be initialized after CallSignalsService because it depends on it,
    // and before CallActionsService / CallHelpersService because they depend on CallHandler.
    let call_handler = Arc::new(Mutex::new(CallHandler::new(
        call_signals_service.clone(),
        mqtt_handler,
        audio_handler,
        ringtone_manager,
    )));
    let call_actions_service = CallActionsService::new(
        Arc::clone(&call_handler),
        Arc::clone(&device_manager),
        net_iface,
        commands_handler,
    );
    let call_helpers_service =
        CallHelpersService::new(Arc::clone(&call_handler), Arc::clone(&device_manager));

    // --- Start MQTT event handler ---
    let mut call_mqtt_event_handler =
        CallEventHandler::new(call_handler, device_manager, event_receiver);
    // Start call_event_handler to listen to events from mqtt_handler
    thread::spawn(move || {
        if let Err(e) = call_mqtt_event_handler.run() {
            eprintln!("CallEventHandler error: {}", e);
        }
    });

    // --- Wrap services as tonic gRPC servers ---
    let system_server = SystemServer::new(system_settings_service);
    let display_server = DisplayServer::new(display_settings_service);
    let audio_server = AudioServer::new(audio_settings_service);
    let ringtone_server = RingtoneServer::new(ringtone_service);
    let pref_call_ids_server = PrefCallIdsServer::new(pref_call_ids_service);
    let pref_models_server = PrefModelsServer::new(pref_model_service);
    let pref_icon_paths_server = PrefIconPathsServer::new(pref_icon_paths_service);
    let pref_short_names_server = PrefShortNamesServer::new(pref_short_names_service);
    let call_signals_server = CallSignalsServer::new(call_signals_service);
    let call_actions_server = CallActionsServer::new(call_actions_service);
    let call_helpers_server = CallHelpersServer::new(call_helpers_service);
    let display_wake_up_server = DisplayWakeUpServer::new(display_wake_up_service);

    // --- Start gRPC server ---
    let addr: SocketAddr = "0.0.0.0:50051".parse()?;

    Server::builder()
        .add_service(system_server)
        .add_service(display_server)
        .add_service(audio_server)
        .add_service(ringtone_server)
        .add_service(pref_call_ids_server)
        .add_service(pref_models_server)
        .add_service(pref_icon_paths_server)
        .add_service(pref_short_names_server)
        .add_service(call_signals_server)
        .add_service(call_actions_server)
        .add_service(call_helpers_server)
        .add_service(display_wake_up_server)
        .serve(addr)
        .await?;

    Ok(())
}
