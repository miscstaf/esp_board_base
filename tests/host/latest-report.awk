# Keep the newest report even if incomplete: old PASS fields must not mask a
# newer failure, lost connection, reboot or truncated capture. Headerless legacy
# fixture/report files retain their existing interpretation.
/^=== .* hardware diagnostics ===/ { report = "" }
{ report = report $0 "\n" }
END { printf "%s", report }
