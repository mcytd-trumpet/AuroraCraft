//! A small fixed-size worker pool: one job queue, N-1 workers, results back
//! through an mpsc channel so the render thread never blocks on generation.

use std::sync::mpsc::{Receiver, Sender};
use std::sync::{Arc, Mutex};
use std::thread::JoinHandle;

pub struct Pool<J: Send + 'static, M: Send + 'static> {
    tx: Option<Sender<J>>,
    handles: Vec<JoinHandle<()>>,
    _marker: std::marker::PhantomData<M>,
}

impl<J: Send + 'static, M: Send + 'static> Pool<J, M> {
    pub fn new<F>(threads: usize, out: Sender<M>, f: F) -> Self
    where
        F: Fn(J) -> M + Send + Sync + 'static,
    {
        let (tx, rx) = std::sync::mpsc::channel::<J>();
        let rx = Arc::new(Mutex::new(rx));
        let f = Arc::new(f);
        let mut handles = Vec::new();
        for i in 0..threads.max(1) {
            let rx = rx.clone();
            let out = out.clone();
            let f = f.clone();
            handles.push(
                std::thread::Builder::new()
                    .name(format!("ac-worker-{i}"))
                    .spawn(move || loop {
                        let job = {
                            let guard = match rx.lock() {
                                Ok(g) => g,
                                Err(_) => break,
                            };
                            guard.recv()
                        };
                        match job {
                            Ok(j) => {
                                let msg = f(j);
                                if out.send(msg).is_err() {
                                    break;
                                }
                            }
                            Err(_) => break,
                        }
                    })
                    .expect("spawn worker"),
            );
        }
        Self {
            tx: Some(tx),
            handles,
            _marker: std::marker::PhantomData,
        }
    }

    pub fn submit(&self, job: J) -> bool {
        match &self.tx {
            Some(tx) => tx.send(job).is_ok(),
            None => false,
        }
    }
}

impl<J: Send + 'static, M: Send + 'static> Drop for Pool<J, M> {
    fn drop(&mut self) {
        self.tx.take();
        for h in self.handles.drain(..) {
            let _ = h.join();
        }
    }
}
