use std::sync::{Arc, Mutex};

use tokio::sync::{broadcast, mpsc};
use tokio_stream::wrappers::ReceiverStream;
use tonic::{Request, Response, Status};

use crate::core::api::proto;
use crate::core::display::display_manager::DisplayManager;

use proto::synapsed::api::call::call_signals_server::CallSignals;

// --- Requests ---
use proto::synapsed::api::call::SubscribeRequest;

// --- Replies ---
use proto::synapsed::api::call::Event;

#[derive(Clone)]
pub struct CallSignalsService {
    event_tx: broadcast::Sender<Event>,
    display_manager: Arc<Mutex<DisplayManager>>,
}

impl CallSignalsService {
    pub fn new(display_manager: Arc<Mutex<DisplayManager>>) -> Self {
        let (event_tx, _) = broadcast::channel(50);

        Self {
            event_tx,
            display_manager,
        }
    }

    /// Trigger to notify frontend when value in CallIcon struct changes (e.g. icon path)
    pub fn trigger_call_state_changed(&self, state: &str) {
        let event = Event {
            event_type: "on_call_state_changed".to_string(),
            state: state.to_string(),
        };

        // send event to subscribers
        let _ = self.event_tx.send(event);
    }
}

#[tonic::async_trait]
impl CallSignals for CallSignalsService {
    type SubscribeStream = ReceiverStream<Result<Event, Status>>;

    async fn subscribe(
        &self,
        request: Request<SubscribeRequest>,
    ) -> Result<Response<Self::SubscribeStream>, Status> {
        let topic = request.into_inner().topic;

        let mut event_rx = self.event_tx.subscribe();

        let (tx, rx) = mpsc::channel(50);
        self.display_manager
            .lock()
            .map_err(|_| Status::internal("Lock failed"))?
            .set_frontend_online(true);

        let display_manager = Arc::clone(&self.display_manager);

        tokio::spawn(async move {
            loop {
                tokio::select! {
                    _ = tx.closed() => break,
                    event = event_rx.recv() => {
                        match event {
                            Ok(event) if event.event_type == topic => {
                                if tx.send(Ok(event)).await.is_err() {
                                    break;
                                }
                            }
                            Ok(_) => {}
                            Err(_) => break,
                        }
                    }
                }
            }

            match display_manager.lock() {
                Ok(display_manager) => display_manager.set_frontend_online(false),
                Err(_) => {
                    eprintln!("Failed to update display frontend status: lock failed");
                }
            }
        });

        Ok(Response::new(ReceiverStream::new(rx)))
    }
}
