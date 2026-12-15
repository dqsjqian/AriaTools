package com.dqsjqian.ariatools.pages

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.dqsjqian.ariatools.AppViewModel

private const val MOD = "sync"

/**
 * SyncPage — Android (Compose) view for the "sync" module.
 * Git sync config form (data dir, remote, branch, user, token) + action buttons.
 *
 * Decomposed into sub-composables:
 *   ConfigForm  — public config fields; the token editor stays local to SyncPage
 *   SyncActions — save/sync/pull/push action buttons
 */
@Composable
fun SyncPage(vm: AppViewModel) {
    val props by vm.props.collectAsState()
    // An untouched field keeps the saved value. Do not put secrets in the
    // shared property map or saved instance state, even during editing.
    var replacement by remember { mutableStateOf("") }
    var clearToken by remember { mutableStateOf(false) }
    Column(
        modifier = Modifier.fillMaxSize().padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text(props["$MOD.title"] ?: "sync", style = MaterialTheme.typography.headlineSmall)
        Text(props["$MOD.hint"] ?: "", style = MaterialTheme.typography.bodySmall)
        Text(props["$MOD.status"] ?: "", style = MaterialTheme.typography.bodyMedium)
        HorizontalDivider()
        ConfigForm(vm, props)
        OutlinedTextField(
            value = replacement,
            onValueChange = { replacement = it; clearToken = false },
            label = { Text(props["$MOD.token_label"] ?: "Token") },
            visualTransformation = androidx.compose.ui.text.input.PasswordVisualTransformation(),
            singleLine = true, modifier = Modifier.fillMaxWidth(),
        )
        if (props["$MOD.token_configured"] == "1") {
            Row {
                androidx.compose.material3.Checkbox(checked = clearToken, onCheckedChange = {
                    clearToken = it
                    if (it) replacement = ""
                })
                Text(props["$MOD.clear_token"] ?: "Clear saved token")
            }
        }
        SyncActions(vm, props) {
            if (clearToken || replacement.isNotEmpty()) vm.setText(MOD, "token", replacement)
            vm.execute(MOD, "saveConfig")
            replacement = ""
            clearToken = false
        }
    }
}

// ─── Sub-composables ──────────────────────────────────────────────────────

@Composable
private fun ConfigForm(vm: AppViewModel, props: Map<String, String>) {
    OutlinedTextField(value = props["$MOD.dataDir"] ?: "", onValueChange = { vm.setText(MOD, "dataDir", it) }, label = { Text(props["$MOD.data_dir"] ?: "Data dir") }, singleLine = true, modifier = Modifier.fillMaxWidth())
    OutlinedTextField(value = props["$MOD.remote"] ?: "", onValueChange = { vm.setText(MOD, "remote", it) }, label = { Text(props["$MOD.remote_label"] ?: "Remote") }, singleLine = true, modifier = Modifier.fillMaxWidth())
    OutlinedTextField(value = props["$MOD.branch"] ?: "", onValueChange = { vm.setText(MOD, "branch", it) }, label = { Text(props["$MOD.branch_label"] ?: "Branch") }, singleLine = true, modifier = Modifier.fillMaxWidth())
    OutlinedTextField(value = props["$MOD.username"] ?: "", onValueChange = { vm.setText(MOD, "username", it) }, label = { Text(props["$MOD.username_label"] ?: "Username") }, singleLine = true, modifier = Modifier.fillMaxWidth())
}

@Composable
private fun SyncActions(vm: AppViewModel, props: Map<String, String>, save: () -> Unit) {
    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Button(onClick = save, modifier = Modifier.weight(1f)) { Text(props["$MOD.save_config"] ?: "Save") }
        Button(onClick = { vm.execute(MOD, "syncNow") }, modifier = Modifier.weight(1f)) { Text(props["$MOD.sync_now"] ?: "Sync") }
    }
    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Button(onClick = { vm.execute(MOD, "pull") }, modifier = Modifier.weight(1f)) { Text(props["$MOD.pull"] ?: "Pull") }
        Button(onClick = { vm.execute(MOD, "push") }, modifier = Modifier.weight(1f)) { Text(props["$MOD.push"] ?: "Push") }
    }
}
