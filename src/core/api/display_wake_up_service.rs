use std::sync::{Arc, Mutex};
use tonic::{Request, Response, Status};

use crate::core::api::proto;
use crate::core::display::display_manager::DisplayManager;

use proto::synapsed::api::display::{
    ClickedReply, display_wake_up_server::DisplayWakeUp,
};

/// Provides the short names displayed on top of each call icons.
pub struct DisplayWakeUpService {
    display_manager: Arc<Mutex<DisplayManager>>,
}

impl DisplayWakeUpService {
    pub fn new(display_manager: Arc<Mutex<DisplayManager>>) -> Self {
        Self { display_manager }
    }
}

#[tonic::async_trait]
impl DisplayWakeUp for DisplayWakeUpService {
    async fn clicked(
        &self,
        _: Request<()>,
    ) -> Result<Response<ClickedReply>, Status> {
        let display_manager = self
            .display_manager
            .lock()
            .map_err(|_| Status::internal("Lock failed"))?;

        let display_was_asleep = display_manager.wake_up();

        Ok(Response::new(ClickedReply { display_was_asleep }))
    }
}
