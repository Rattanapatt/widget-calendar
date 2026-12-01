#pragma once
// "Start with Windows": HKCU\Software\Microsoft\Windows\CurrentVersion\Run\AnnualCalendar.

// True if the Run value exists and points at this executable.
bool IsAutostartEnabled();
bool SetAutostart(bool enabled);
