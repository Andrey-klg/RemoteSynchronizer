RemoteSychronizer 1.0 — Client–Server File Synchronization
C++17 / Qt Widgets / Qt 5.15.2
RUNNING THE PREBUILT WINDOWS VERSION
Extract the entire archive. Run bin/RemoteSychronizer.exe. The DLLs and subdirectories from bin must remain alongside the executable. Qt does not need to be installed to run the application.

Build: Windows x64, Qt 5.15.2, MinGW GCC 7.3.0.

At startup, select “Synchronization Server” or “Client”.

Appearance: a dark theme with turquoise and purple accents, sidebar navigation, a status table, and an event log. The design is inspired by GitKraken; no third-party GitKraken images, logos, or assets are used.
GETTING STARTED
1. On the server, open “Connection”. The local IP address 0.0.0.0 means all IPv4 interfaces. The default port is 45454.
2. Use “+ Directory” and “+ Files” to select shared resources. Select resources with distinct names. Overlapping paths are not allowed: selecting the parent folder is sufficient.
3. Enter a password manually or click “Generate” to create an eight-character password consisting of Latin letters and digits. Click “Start Server”. If the password field is empty, an eight-character password is generated automatically. Give the client the password and the server’s actual IP address shown in the log. Do not use 0.0.0.0 on the client; 127.0.0.1 can be used to test two instances of the application on the same computer.
4. On the client, enter the server’s IP address or hostname and TCP port in “Connection”. Select a dedicated synchronization directory, enter the password, and connect.
5. After authentication, the resource list will load. Click “Synchronize”. During the first synchronization, new files are merged in both directions.
6. When changes are detected, the indicator turns yellow and the application displays a notification. Click “Synchronize” again to apply the changes.
The server must remain running while the client connects and synchronizes data. Allow incoming TCP connections on the selected port in the server’s firewall.

Network settings, the resource list, and the client directory are saved. The client password is not written to disk. The server password is entered manually or generated as an eight-character password; an entered password is not replaced when the server starts. While the server is running, the password field and the generation button are disabled.
RESOURCE LAYOUT
For a server-selected directory such as D:/Projects/Design, the client creates:
<client directory>/Design/…
For an individually selected file such as D:/Reports/report.txt, the client creates:
<client directory>/report/report.txt
This wrapper directory provides a separate resource namespace for storing conflicting versions of an individual file.

New files inside selected directories are synchronized. The client does not upload unrelated files outside the selected resources’ namespaces.
HOW CHANGES ARE DETECTED AND TRANSFERRED
File contents are compared using SHA-256, rather than relying solely on modification times or file sizes. Identical files are neither transferred nor overwritten. A modified file is transferred in full, in 64 KiB chunks; differences between individual chunks are not calculated. The entire file being transferred is never held in memory.

The state of the last SUCCESSFUL synchronization is saved on the client separately for each “server resource set + client directory” pair. This allows the application to distinguish new files from deleted files and determine which side modified the shared version. Renaming is treated as deleting the old name and creating a new one.

If a file has been modified on both the server and the client, both versions are preserved: the server version keeps the original name, while the client version receives the suffix .conflict-client-<identifier>. Both versions end up on both computers.

File–directory conflicts and names that differ only in letter case require manual renaming; the application reports these conflicts without replacing the affected object.
CONFIRMING DELETIONS
A complete synchronization plan is prepared before any changes are made. If deletions are detected relative to the last successful synchronization, a separate dialog displays a scrollable list showing the side on which each deletion occurred and the action that will be performed on the other side.

“Cancel”, Escape, and closing the confirmation dialog cancel the entire current synchronization run. Until confirmation is given, no deletions, downloads, uploads of ordinary changes, or creation of conflict copies take place.

“Continue” authorizes the entire displayed plan, including propagating deletions. Before each file is deleted, the application checks that the remaining copy has not changed since the comparison. The file is moved to an application-managed trash directory:
<resource root>/.qtsync-trash/<original subdirectories>/<UTC-time-ID>/<filename>
For an individually selected server file, the trash directory is located in its parent directory. On the client, it is located inside that resource’s wrapper directory.

If a deletion conflicts with a modified copy, the dialog indicates this; proceeding also preserves that modified copy in the trash directory.

Directories are deleted only after their child files have been processed, and only if they are empty. The resource root is preserved. The virtual root of an individual file is not deleted.

This trash directory is separate from the Windows Recycle Bin, is not emptied automatically, and is not transferred over the network. To restore a file, stop synchronization, find the required file in .qtsync-trash, and copy it back under its original name on BOTH sides. The next synchronization will record the restored version.

On the first connection, no history exists yet: a file missing on one side is treated as a new file on the other side, rather than as a deletion. Do not delete the state history files if you need deletion detection to continue working.
CHANGE DETECTION AND THE SYSTEM TRAY
QFileSystemWatcher monitors file system events with a 700 ms delay. A full checksum scan also runs every 10 seconds to detect content changes and cases where watcher events are missed.

Scans, file operations, and networking run in a worker QThread, outside the GUI thread. The server notifies authenticated clients about changes; the client also periodically retrieves an up-to-date manifest.

Closing the main window minimizes the application to the system tray, if available. The tray icon reflects the current status, displays notifications, and provides commands to open the application, synchronize, and exit. To close the application completely, use “Exit Application” or “Exit” in the tray menu. If the system tray is unavailable, closing the window exits the application.
PROTOCOL AND DATA PROTECTION
TCP framing: a four-byte length in network byte order followed by UTF-8 JSON. File data is Base64-encoded and transferred in 64 KiB chunks, with acknowledgments to limit network buffering.

Authentication uses a one-time challenge and HMAC-SHA256; the password itself is not transmitted over the network. The server also proves to the client that it knows the password.

File contents and the manifest are NOT ENCRYPTED. Use a trusted local network or a VPN. TLS is not implemented; this application is not intended for direct use over the public Internet. Any authenticated client has read and write access to the selected resources.

Files are received using QSaveFile with directWriteFallback disabled, and SHA-256 and file size are verified before commit. If the connection is interrupted, a partial file does not replace the original.

Before replacement or deletion, the original version is checked again to detect external changes made during transfer or while awaiting confirmation.

Only one client may write at a time. The connection limit is 16.

Operations are atomic for an INDIVIDUAL file, rather than for the entire resource set. If an error occurs after the plan has been confirmed and several files have been processed successfully, completed actions remain in effect. The overall history is not updated until the states match completely; another synchronization will compare the data again. A partially transferred file is transferred again from the beginning on the next run.

Paths are validated against the selected resources; ../, absolute network paths, NTFS alternate data streams, unsafe Windows names, links, and junctions are prohibited. Internal directories with the .qtsync- prefix are excluded from synchronization.

Local resources must belong to a trusted user: protection against malicious concurrent path substitution by another local process is not claimed.
PRACTICAL LIMITATIONS
Each resource set may contain no more than 50,000 files and directories; a manifest network message may not exceed 16 MiB. Nested paths are limited to 2,048 characters, and each name component is limited to 240 characters. Operating system path-length restrictions also apply.

Full hashing may take a long time for large collections.

File contents are transferred; permissions, ACLs, alternate data streams, metadata, original modification times, and application locks are not synchronized.

Regular files and directories are supported. The selected server root paths must exist when the server starts. Their contents may change afterward.

Use one client instance per local directory.

A session may remain without network activity for no more than 10 minutes; after this limit is exceeded, reconnect and restart synchronization.
BUILDING IN QT CREATOR — RECOMMENDED METHOD
Open RemoteSychronizer.pro, select a Qt 5.15.2 Desktop Kit (MinGW or MSVC), build in Release mode, and run. No additional libraries are required: the application uses Qt Core, Gui, Widgets, and Network.

From a terminal configured for the selected MinGW Kit:
mkdir build
cd build
<path to Qt 5.15.2>/bin/qmake ../RemoteSychronizer.pro CONFIG+=release CONFIG-=debug
mingw32-make -j4
For MSVC, use a developer terminal for the appropriate architecture, qmake from the MSVC build of Qt, and nmake instead of mingw32-make.

To deploy to another Windows computer, run the following from a terminal configured for the same Kit:
windeployqt --release --compiler-runtime release/RemoteSychronizer.exe
A CMakeLists.txt is also provided for a standard installed Qt Kit:
cmake -S . -B build-cmake -DCMAKE_PREFIX_PATH=<installed Qt 5.15.2 directory>
cmake --build build-cmake --config Release
Use a compiler compatible with the selected Qt build.

The tested prebuilt version included in the archive was built using Qt 5.15.2 qmake.
RUNNING WITHOUT A GUI
The password can be supplied through the DATASYNC_PASSWORD environment variable.

For the CLI server, provide a non-empty password through DATASYNC_PASSWORD or --password.
RemoteSychronizer.exe --headless-server --host 0.0.0.0 --port 45454 --share D:/Data --id my-server
RemoteSychronizer.exe --headless-client --host 192.168.1.10 --port 45454 --destination D:/Mirror
By default, the CLI client displays the deletion list and the prompt Continue? [y/N]. Only y or Y permits continuation. --delete-policy cancel always cancels when deletions are detected; --delete-policy continue explicitly allows them without an interactive prompt. The GUI always displays a confirmation dialog, regardless of the CLI policy.

Exit codes: 0 — success, 1 — error, 2 — canceled due to deletions.

--share may be specified multiple times. --id must remain the same between runs to preserve the association with the history. If --id is omitted, the saved UUID is used.
