# Live-input pipe cleanup

Approved engine-side fix for the Fenn tile/editor webcam sharing work. Source
capture remains in the user-session helper; the camera engine only reads frames.
No frame wire-format or registration CLSID changed.

The pipe reader uses overlapped reads, checks stop every 50 ms while waiting,
and drains cancellation before releasing OVERLAPPED/event/buffer storage. This
prevents SourceCapture destruction from joining a worker blocked indefinitely
on a silent or partially written pipe.

`engine/tests/capture_pipe_test.cpp` is a synthetic Windows regression fixture.
It does not open a camera, alter a scene, or change camera registration. With
MinGW-w64, link it and `engine/compositor/source_capture.cpp` against mf, mfplat,
mfreadwrite, mfuuid, ole32, gdi32, user32 and uuid. On the development Windows PC,
silent/partial-header/partial-payload/complete-frame cases stopped in
30/32/0/0 ms respectively. The MSVC DLL build passed GitHub Actions run
49504307293 for source commit 0f97dc9.

The controller/editor/helper integration lives on the `files` branch. It adds
multiple readers sharing one capture and removes the editor's second physical
webcam session. Integrate this engine cleanup together with those package
changes; the bundled DLL on files contains this exact engine fix.
