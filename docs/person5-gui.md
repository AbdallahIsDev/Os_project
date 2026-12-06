# Person 5 — GUI (Qt)

Branch: `feature/gui`
Files you create: `src/gui/MainWindow.h`, `src/gui/MainWindow.cpp`
Framework: **Qt Widgets only.** Not Win32, not ImGui, not web.

## Your job in one line

One window: pick the system (Shared Memory / Network), see messages,
type a message, press Send. Connect it to Person 2 (sync) and Person 4 (client) last.

## Work with dummy data FIRST (backend is not ready yet)

Do not wait for anyone. Build the full window with fake behavior:

1. Start screen: choose your name/role (A or B for shared memory;
   your name + server IP/port for network), then a button to open chat.
2. Chat screen: message list, text box, Send button. Enter/button sends
   your message into the list as "me".
3. Simulate the other side: after ~1 second, a fake reply appears as
   "other" (example text: `Person B (dummy): hello`). A timer is fine.
4. Mark the mode clearly as **Dummy mode** while backend is not connected.
   When the window works with dummy data on your PC, you are ~70% done.

## Steps (in this order)

1. Make a Qt Widgets hello-window build in VS Code with MinGW.
   Your Qt version must match your MinGW — record the exact Qt version
   at the bottom of this file so everyone installs the same one.
2. Build start screen + chat screen with dummy behavior above.
3. Shared-memory mode: worker thread calls Person 2's
   `Synchronization::send()/receiveTimeout()` (already finished — see
   `docs/person2-synchronization.md`). Thread posts received messages to
   the window with Qt signals/slots. **Never call blocking receive on the UI thread.**
4. Network mode: same pattern with Person 4's `Client`
   (worker thread + signals/slots). Server IP/port from the start screen.
5. Push branch, write 3–5 lines at the bottom of this file (Qt version + how tested).

## Done when

- [ ] Window builds/runs on a clean PC with only Qt+MinGW installed.
- [ ] Dummy mode: send works, fake reply appears, switching screens works.
- [ ] Shared-memory mode: two windows (A and B) on one PC chat for real.
- [ ] Network mode: window on PC 2 chats with server on PC 1.
- [ ] No frozen window while waiting for messages (worker threads used).

## Viva questions to prepare

- Qt signals/slots: how does a worker thread safely update the window?
- Why must blocking network/shared-memory calls stay off the UI thread?
- How does the user choose between the two systems in your UI?
- What bytes/struct pass from your window to Person 2 / Person 4 code?
