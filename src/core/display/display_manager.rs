use serde::{Deserialize, Serialize};
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use tempfile::NamedTempFile;
use std::sync::{mpsc, Arc, Mutex};
use std::thread;
use std::time::Duration;

use crate::platform::linux::display_controller::DspCtrl;

#[derive(Serialize, Deserialize, Debug)]
pub struct InternalDisplaySettingsCache {
    // Brightness of display in percent from 0 -> 100
    pub brightness: u32,

    // Time between no touch-activity and display turing off
    #[serde(rename = "displayTime")]
    pub display_time: u32,
}

pub struct DisplayManager {
    internal_display_settings_cache: InternalDisplaySettingsCache,
    internal_display_settings_path: PathBuf,
    display_controller: Arc<Mutex<DspCtrl>>,
    state: Arc<Mutex<SharedDisplayState>>,
    reset_tx: mpsc::Sender<()>,
}

#[derive(Debug)]
struct SharedDisplayState {
    brightness: u32,
    display_time: u32,
    sleeping: bool,
    frontend_online: bool,
}

/// Internal functions except for new for impl setup
impl DisplayManager {
    pub fn new(display_controller: DspCtrl) -> Result<Self, Box<dyn std::error::Error>> {
        let internal_display_settings_path = setup_path()?;

        let mut cache = InternalDisplaySettingsCache {
            brightness: 100,
            display_time: 60,
        };

        // Load existing configuration into runtime cache.
        if internal_display_settings_path.is_file() {
            let json = read_from_disk(&internal_display_settings_path)?;
            cache = serde_json::from_str(&json)?;
        } else {
            let json_string = serde_json::to_string_pretty(&cache)?;
            save_to_disk(&json_string, &internal_display_settings_path)?;
        }

        let state = Arc::new(Mutex::new(SharedDisplayState {
            brightness: cache.brightness,
            display_time: cache.display_time,
            sleeping: false,
            frontend_online: false,
        }));
        let (reset_tx, reset_rx) = mpsc::channel::<()>();

        let controller = Arc::new(Mutex::new(display_controller));
        let timer_ctrl = Arc::clone(&controller);

        let manager = Self {
            internal_display_settings_cache: cache,
            internal_display_settings_path,
            display_controller: controller,
            state: Arc::clone(&state),
            reset_tx,
        };

        let timer_state = Arc::clone(&state);
        thread::spawn(move || {
            loop {
                let (timeout_secs, sleeping, frontend_online) = {
                    let s = timer_state.lock().unwrap();
                    (s.display_time, s.sleeping, s.frontend_online)
                };

                if !frontend_online || timeout_secs == 0 {
                    if reset_rx.recv().is_err() {
                        break;
                    }
                    continue;
                }

                match reset_rx.recv_timeout(Duration::from_secs(timeout_secs as u64)) {
                    Ok(()) => {} // Restart timer
                    Err(mpsc::RecvTimeoutError::Disconnected) => break,
                    Err(mpsc::RecvTimeoutError::Timeout) => {
                        if !sleeping {
                            let mut s = timer_state.lock().unwrap();
                            if s.frontend_online && !s.sleeping {
                                s.sleeping = true;
                                timer_ctrl.lock().unwrap().set_display(false, 0);
                            }
                        }
                    }
                }
            }
        });

        Ok(manager)
    }

    fn save_internal_display_settings(&self) -> Result<(), Box<dyn std::error::Error>> {
        let json_string = serde_json::to_string_pretty(&self.internal_display_settings_cache)?;

        save_to_disk(&json_string, &self.internal_display_settings_path)
    }

    /// Loads both internal and config data and stores it in runtime struct cache
    fn load(&mut self) -> Result<(), Box<dyn std::error::Error>> {
        if self.internal_display_settings_path.is_file() {
            let internal_display_settings_json =
                read_from_disk(&self.internal_display_settings_path)?;
            self.internal_display_settings_cache =
                serde_json::from_str(&internal_display_settings_json)?;
        }

        Ok(())
    }
}

/// External functions called e.g by the grpc_server
impl DisplayManager {
    pub fn get_brightness(&self) -> u32 {
        self.internal_display_settings_cache.brightness
    }

    pub fn get_display_time(&self) -> u32 {
        self.internal_display_settings_cache.display_time
    }

    pub fn set_brightness(&mut self, val: u32) -> Result<(), Box<dyn std::error::Error>> {
        if val > 100 {
            return Err("brightness must be between 0 and 100".into());
        }

        self.display_controller.lock().unwrap().set_display(true, val);

        {
            let mut s = self.state.lock().unwrap();
            s.brightness = val;
            s.sleeping = false;
        }

        self.internal_display_settings_cache.brightness = val;
        self.save_internal_display_settings()?;
        let _ = self.reset_tx.send(());
        Ok(())
    }

    pub fn set_display_time(&mut self, val: u32) -> Result<(), Box<dyn std::error::Error>> {
        {
            let mut s = self.state.lock().unwrap();
            s.display_time = val;
        }

        self.internal_display_settings_cache.display_time = val;
        self.save_internal_display_settings()?;
        let _ = self.reset_tx.send(());
        Ok(())
    }

    pub fn wake_up(&self) -> bool {
        let restore_brightness = {
            let mut s = self.state.lock().unwrap();
            let was_sleeping = s.sleeping;
            s.sleeping = false;
            was_sleeping.then_some(s.brightness)
        };

        if let Some(val) = restore_brightness {
            self.display_controller.lock().unwrap().set_display(true, val);
        }

        let _ = self.reset_tx.send(());
        restore_brightness.is_some()
    }

    pub fn set_frontend_online(&self, online: bool) {
        let mut state = self.state.lock().unwrap();
        state.frontend_online = online;

        if !online && state.sleeping {
            state.sleeping = false;
            self.display_controller
                .lock()
                .unwrap()
                .set_display(true, state.brightness);
        }

        drop(state);
        let _ = self.reset_tx.send(());
    }
}

fn setup_path() -> Result<PathBuf, Box<dyn std::error::Error>> {
    let internal_display_settings_path = crate::app_paths::state_dir().join("display.json");

    Ok(internal_display_settings_path)
}

fn save_to_disk(data: &str, file_path: &Path) -> Result<(), Box<dyn std::error::Error>> {
    let parent = file_path.parent().unwrap_or_else(|| Path::new("."));

    fs::create_dir_all(parent)?;

    let mut tmp = NamedTempFile::new_in(parent)?;
    tmp.write_all(data.as_bytes())?;
    tmp.flush()?;
    tmp.persist(file_path)?;

    Ok(())
}

fn read_from_disk(file_path: &Path) -> Result<String, Box<dyn std::error::Error>> {
    Ok(fs::read_to_string(file_path)?)
}
