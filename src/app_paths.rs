use std::path::PathBuf;

pub fn app_root() -> PathBuf {
    std::env::var_os("SYNAPSE_HOME")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from(env!("CARGO_MANIFEST_DIR")))
}

pub fn config_dir() -> PathBuf {
    std::env::var_os("SYNAPSE_CONFIG_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| app_root().join("config"))
}

pub fn state_dir() -> PathBuf {
    std::env::var_os("SYNAPSE_STATE_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| app_root().join("internal"))
}
