package uk.ac.dur.cosma.hdfstream;

import java.util.concurrent.Semaphore;


final class LazyPermit implements AutoCloseable {

    private final Semaphore sem;
    private boolean held = false;

    LazyPermit(Semaphore sem) { this.sem = sem; }

    public void ensureAcquired() {

        /* Do nothing if we have no semaphore */
        if(sem == null)return;

        /* Do nothing if we already acquired a permit */
        if(held)return;

        /* Acquire a permit from the semaphore (may block) */
        sem.acquireUninterruptibly();

        /* Record that we acquired a permit */
        held = true;
    }

    @Override
    public void close() {
        if (held) {
            sem.release();
            held = false;
        }
    }
}
