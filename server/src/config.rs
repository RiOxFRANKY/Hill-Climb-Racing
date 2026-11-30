//! Server settings, from the command line.

use std::net::SocketAddr;
use std::time::Duration;

#[derive(Clone, Debug)]
pub struct Config {
    /// Where to listen for players.
    pub addr: SocketAddr,
    /// Metres from the start to the finish line, or `None` for the whole
    /// course, to the map's own finish line: for a race whose host does not
    /// choose in time.
    pub race_length: Option<f64>,
    /// The race lengths a host can choose from, in metres; 0 is the whole
    /// course.
    pub lengths: Vec<f64>,
    /// How long a race's host (the player who waited longest) has to choose
    /// its map and length before the server picks.
    pub choose_time: Duration,
    /// Metres between checkpoints, where a car that crashes goes back to.
    pub checkpoint_every: f64,
    /// From `match_found` to `go`.
    pub countdown: Duration,
    /// How long the others have to finish once someone has won.
    pub finish_grace: Duration,
    /// How often everyone's cars are sent out.
    pub tick: Duration,
    /// The maps races are drawn from (the game's map numbers, 0-4).
    pub maps: Vec<u8>,
}

impl Default for Config {
    fn default() -> Self {
        Config {
            addr: SocketAddr::from(([0, 0, 0, 0], 9001)),
            race_length: None,
            lengths: vec![0.0, 1000.0, 2000.0, 3000.0, 5000.0],
            choose_time: Duration::from_secs(30),
            checkpoint_every: 250.0,
            countdown: Duration::from_secs(5),
            finish_grace: Duration::from_secs(60),
            tick: Duration::from_millis(50),
            maps: vec![0, 1, 2, 3, 4],
        }
    }
}

pub const USAGE: &str = "\
hillclimb-server: matchmaking and race relay for online races

Options:
  --addr <host:port>      where to listen (default 0.0.0.0:9001)
  --race-length <m|full>  start to finish in metres, or full for the whole
                          course to the map's finish line, when the host
                          does not choose in time (default full)
  --lengths <list>        race lengths a host can choose, in metres, with
                          full for the whole course (default
                          full,1000,2000,3000,5000)
  --choose-time <s>       time the host has to choose (default 30)
  --checkpoint-every <m>  metres between checkpoints (default 250)
  --countdown <seconds>   from a match being found to the start (default 5)
  --finish-grace <s>      time the others get after the winner (default 60)
  --maps <list>           maps to race on, 0-4, comma-separated (default all)
  -h, --help              show this
";

impl Config {
    /// Reads the options after the program name. `Ok(None)` means help was
    /// asked for.
    pub fn from_args(args: impl IntoIterator<Item = String>) -> Result<Option<Config>, String> {
        let mut config = Config::default();
        let mut args = args.into_iter();
        while let Some(arg) = args.next() {
            let mut value = |name: &str| args.next().ok_or(format!("{name} needs a value"));
            match arg.as_str() {
                "-h" | "--help" => return Ok(None),
                "--addr" => {
                    let v = value("--addr")?;
                    config.addr = v.parse().map_err(|_| format!("bad address {v:?}"))?;
                }
                "--race-length" => {
                    let v = value("--race-length")?;
                    config.race_length = if v.eq_ignore_ascii_case("full") {
                        None
                    } else {
                        Some(
                            v.parse::<f64>()
                                .ok()
                                .filter(|m| m.is_finite() && *m >= 100.0)
                                .ok_or(format!("bad race length {v:?} (at least 100 m, or full)"))?,
                        )
                    };
                }
                "--lengths" => {
                    let v = value("--lengths")?;
                    let lengths: Option<Vec<f64>> = v
                        .split(',')
                        .map(|m| {
                            let m = m.trim();
                            if m.eq_ignore_ascii_case("full") {
                                Some(0.0)
                            } else {
                                m.parse::<f64>().ok().filter(|m| m.is_finite() && *m >= 100.0)
                            }
                        })
                        .collect();
                    config.lengths = lengths
                        .filter(|l| !l.is_empty())
                        .ok_or(format!("bad length list {v:?} (metres, at least 100, or full)"))?;
                }
                "--choose-time" => config.choose_time = seconds(&value("--choose-time")?)?,
                "--checkpoint-every" => {
                    let v = value("--checkpoint-every")?;
                    config.checkpoint_every = v
                        .parse::<f64>()
                        .ok()
                        .filter(|m| m.is_finite() && *m >= 20.0)
                        .ok_or(format!("bad checkpoint spacing {v:?} (at least 20 m)"))?;
                }
                "--countdown" => config.countdown = seconds(&value("--countdown")?)?,
                "--finish-grace" => config.finish_grace = seconds(&value("--finish-grace")?)?,
                "--maps" => {
                    let v = value("--maps")?;
                    let maps: Result<Vec<u8>, _> = v.split(',').map(|m| m.trim().parse::<u8>()).collect();
                    config.maps = maps
                        .ok()
                        .filter(|m| !m.is_empty() && m.iter().all(|&n| n <= 4))
                        .ok_or(format!("bad map list {v:?} (numbers 0-4)"))?;
                }
                other => return Err(format!("unknown option {other:?}")),
            }
        }
        Ok(Some(config))
    }
}

fn seconds(v: &str) -> Result<Duration, String> {
    v.parse::<f64>()
        .ok()
        .filter(|s| s.is_finite() && *s >= 0.0)
        .map(Duration::from_secs_f64)
        .ok_or(format!("bad number of seconds {v:?}"))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn parse(args: &[&str]) -> Result<Option<Config>, String> {
        Config::from_args(args.iter().map(|s| s.to_string()))
    }

    #[test]
    fn defaults_and_options() {
        let c = parse(&[]).unwrap().unwrap();
        assert_eq!(c.addr.port(), 9001);
        assert_eq!(c.race_length, None, "the whole course by default");
        let c = parse(&["--race-length", "FULL"]).unwrap().unwrap();
        assert_eq!(c.race_length, None);
        let c = parse(&["--addr", "127.0.0.1:7000", "--race-length", "800", "--maps", "0, 4", "--countdown", "2.5"])
            .unwrap()
            .unwrap();
        assert_eq!(c.addr.to_string(), "127.0.0.1:7000");
        assert_eq!(c.race_length, Some(800.0));
        assert_eq!(c.maps, vec![0, 4]);
        assert_eq!(c.countdown, Duration::from_millis(2500));
        let c = parse(&["--lengths", "full, 1500", "--choose-time", "10"]).unwrap().unwrap();
        assert_eq!(c.lengths, vec![0.0, 1500.0]);
        assert_eq!(c.choose_time, Duration::from_secs(10));
    }

    #[test]
    fn bad_options_are_explained() {
        assert!(parse(&["--maps", "7"]).is_err());
        assert!(parse(&["--race-length", "5"]).is_err());
        assert!(parse(&["--lengths", "full,50"]).is_err());
        assert!(parse(&["--addr"]).is_err());
        assert!(parse(&["--nope"]).is_err());
        assert!(parse(&["--help"]).unwrap().is_none());
    }
}
