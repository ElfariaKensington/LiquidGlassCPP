import re,textwrap
# tag, name, markup, primary event, task, usage, C++ type
specs=[
('surface','Surface','','lg-ready','Share one canvas between controls.','Put controls directly inside the surface. Wait for `lg-ready` before uploading custom pixels. Listen for `lg-error` on the surface itself. Move the slider and click the button to read its current value.','GlassApp'),
('button','Glass button','icon="plus" prism>Add','click','Trigger an action with a label or symbol.','Press, drag outside and release. The counter should stay unchanged. Use `click` so keyboard activation and a valid release share the same code. Use `trailing` to place the icon after the label.','GlassButton ios::Button'),
('glass','Interactive glass','clear raised>Hold here','none','Give a decorative area contact feedback.','Hold and move over the material to see its response. For an action such as opening a file use [a button](#web/lg-button). Use CSS to size the entire region that should respond.','InteractiveGlass ios::GlassEffectView'),
('switch','Switch','aria-label="Live preview" checked>','change','Enable or disable one setting.','Drag the thumb or click the switch. Store `control.checked` as a Boolean. Restore it with `control.checked = false`. Writing `checked="false"` keeps the attribute present and the switch on.','Switch ios::Switch'),
('slider','Slider','aria-label="Volume" min="0" max="100" step="5" value="35">','input','Adjust a continuous or stepped value.','Drag to update the readout. Use `input` for inexpensive live feedback. Commit expensive work on `change`. Keep the initial value within the range and choose a positive step.','Slider ios::Slider'),
('segmented','Segmented control','aria-label="Range" labels="Day|Week|Month" value="1">','change','Switch between related views in place.','Week starts selected because the first segment is index 0. Keep the display labels and your view array in the same order. Store a stable key in your application if you reorder them.','SegmentedControl ios::SegmentedControl'),
('pages','Page indicator','aria-label="Photo" count="5" value="1">','change','Show position in a sequence of pages.','Press or drag across the dots to reveal the capsule. Move the gallery to `control.value` when the choice changes. On swipe, update the indicator from your gallery. The indicator does not own the pages.','ios::PageControl'),
('checkbox','Checkbox','checked>Show captions','change','Let a user pick any number of independent options.','Click the label as well as the box. Keep separate Boolean values for each option. Use [radio buttons](#web/lg-radio) for a single choice.','Checkbox'),
('radio','Radio group','name="units" checked>Metric','change','Choose one option in a group.','Both controls share `name="units"` on the same surface. During initialization set `checked` on one member. To update the group from code, assign the checked state of each peer explicitly.','Checkbox'),
('progress','Progress track','aria-label="Transfer" value="35" max="100">','none','Display completion of background work.','Use Advance to simulate completed work. Set the track value yourself. Pair the track with readable text, and keep the same units for `max` and `value`.','ProgressTrack'),
('field','Text field','aria-label="Name" placeholder="Your name">','input','Edit a short string.','Type a name. The readout follows each edit. Save the value on commit and validate it in your application. A placeholder disappears as soon as the user types, so provide a permanent label.','BasicTextField'),
('search','Search field','aria-label="Filter" placeholder="Search cities">','input','Filter results and handle Return.','Search for Rome or Tokyo, then clear the query. Use `input` to update suggestions. Listen for `submit` directly on the field when Return should launch a separate search.','BasicTextField ios::SearchBar'),
('textarea','Text area','aria-label="Notes" placeholder="Add notes">','input','Collect text across multiple lines.','Type several lines. The sample counts lines as you edit. Set the height with CSS and save the string with its newline characters intact.','TextArea'),
('date','Date picker','aria-label="Start date" value="2027-01-15">','change','Edit a calendar date using segments.','Select a segment and change its value. Use a zero-padded `YYYY-MM-DD` string. Keep it as a local calendar date when a time zone conversion would change the day.','DatePicker'),
('time','Time picker','aria-label="Start time" value="09:30">','change','Edit hours and minutes.','Select the hour or minute segment. Use a 24-hour `HH:mm` string. Combine the time with an explicit date and time zone when scheduling an event.','DatePicker'),
('push','Push button','>Apply','click','Run a desktop-style command.','Click Apply twice or activate it with the keyboard. The counter advances once per activation. Set `control.disabled = true` while a long command is running.','PushButton'),
('popup','Pop-up button','aria-label="Size" labels="Small|Medium|Large" value="1">','change','Choose a value from a compact desktop list.','Open the list, choose a size and check the index. Medium starts at index 1. Reserve space around the button for the expanded list. Use [Menu](#web/lg-menu) for commands.','PopUpButton'),
('menu','Action menu','aria-label="Document actions" icon="ellipsis" labels="Copy|Share|Delete" icons="doc.on.doc|square.and.arrow.up|trash">','change','Show commands from a compact mobile trigger.','Open the trigger and choose an action. Each label needs a matching icon when using `icons`. This example only prints the chosen action. The menu uses the navigation bar’s morphing transition.','ios::MorphingMenu ios::NavigationBar'),
('tabs','Tab bar','aria-label="Sections" labels="Today|Saved|Search" icons="clock|heart|magnifyingglass" value="0">','change','Navigate between top-level sections.','Pick a tab to update the selection. Use the index to reveal the corresponding view and preserve each section’s scroll position in your application.','ios::TabBar'),
('toolbar','Toolbar','aria-label="Actions" labels="New|Share|Save" icons="plus|square.and.arrow.up|bookmark">','change','Place related actions in a row.','Choose an action to see its index. Add `selectable` when the last choice should remain highlighted. Use a tab bar for persistent top-level destinations.','ios::Toolbar'),
('sidebar','Sidebar','aria-label="Folders" labels="Inbox|Saved|Trash" icons="tray|bookmark|trash" value="0">','change','Show a vertical section selector.','Choose a folder. To switch to a tab bar on narrow screens, give both controls the same labels and copy the selected index before changing which one is visible.','ios::TabBar'),
('navigation','Navigation bar','labels="Back|Add" icons="chevron.left|plus">Notes','change','Pair a title with navigation and actions.','The first action is the leading item. Use the event index to route Back and Add separately. The title comes from the element’s text content.','ios::NavigationBar'),
('table','Table','aria-label="Orders" labels="Product|Units" widths="auto|80">','change','Display rows with aligned columns.','Choose a row. The column labels and each row must have matching lengths. Assign a new `.rows` array after sorting or filtering, and resolve the selected index against that visible array.','TableView'),
('outline','Outline','aria-label="Files">','expand','Browse grouped rows.','Expand and collapse a group. Each row starts with its group name followed by child labels. Listen on the element for `expand` and `collapse`. Their `detail` holds the group index.','OutlineView'),
('sheet','Sheet','labels="Delivery tomorrow|Standard shipping">Order details','close','Present supporting information in a sheet.','Open it and drag to dismiss. Each label adds a line of content. The title and lines come from the element. Place the opener beside the sheet in the same surface.','ios::Sheet'),
('popover','Popover','anchor="launch" labels="Updated today|Three versions">History','close','Attach brief information to another control.','Open the popover and click away. The `anchor` is the opener’s ID without a hash. Keep both inside the same surface and leave room for the panel.','ios::Popover'),
('cover','Full-screen cover','>Preview','close','Present the backdrop across the entire surface.','Open the preview and dismiss it. The visible area is bounded by the surrounding canvas. Size the surface to the viewport for a page-sized cover.','ios::FullScreenCover'),
('alert','Alert','message="Discard the current edits?" labels="Cancel|Discard" destructive>Unsaved changes','close','Ask for a decision before discarding changes.','Try both actions. The first is Cancel when there are multiple actions. The sample reports the result and leaves the data alone. Only perform the destructive action for the explicit Discard index.','ios::Alert'),
('confirm','Confirmation dialog','message="Select an action" labels="Cancel|Archive">Archive this note?','close','Confirm a specific action.','Open and dismiss the dialog, then select Archive. The last action is the default. Handle `-1` as dismissal when no action ID is returned. Only archive for index 1.','ios::ConfirmationDialog')]
def specimen(t,markup,event):
 platform='desktop' if t in 'push popup checkbox radio progress field textarea date time table outline'.split() else 'ios'
 h=408 if event=='close' else 324 if t in ['table','outline','sidebar','menu','popup'] else 164
 attrs=f'platform="{platform}" backdrop="mesh" theme="light"'
 inner=f'<lg-{t} id="control" '+markup+f'</lg-{t}>'
 inner=inner.replace(' >','>')
 script=''
 helper='Interact with the control'
 if t=='surface':
  inner='<lg-slider id="control" aria-label="Volume" value="0.4"></lg-slider>\n<lg-button id="apply" icon="checkmark">Apply</lg-button>'
  script='document.querySelector("#apply").onclick = () => {\n  show("Volume " + Math.round(control.value * 100) + "%");\n};'
  helper='Drag the slider, then choose Apply'
 elif t=='radio':
  inner+='\n<lg-radio name="units">Imperial</lg-radio>'
  script='control.parentElement.addEventListener("change", e => {\n  if (e.target.checked) show(e.target.textContent);\n});'
 elif t=='progress':
  inner+='\n<lg-button id="advance">Advance</lg-button>'
  script='document.querySelector("#advance").onclick = () => {\n  control.value = (control.value + 5) % 105;\n  show(control.value + "%");\n};'
  helper='35%'
 elif event=='click':
  script='let clicks = 0;\ncontrol.addEventListener("click", () => show("Clicks " + ++clicks));'
  helper='Clicks 0'
 elif event=='close':
  inner='<lg-button id="launch">Open '+t+'</lg-button>\n'+inner
  script='document.querySelector("#launch").onclick = () => {\n  control.open = true;\n};\ncontrol.addEventListener("close", e => {\n  show(e.detail === -1 ? "Dismissed" : "Action " + e.detail);\n});'
  helper='Open the '+t+' to try it'
 elif t=='outline':
  script='control.rows = [["Music", "Mixes", "Live"], ["Art", "Prints", "Books"]];\nfor (const type of ["expand", "collapse"]) {\n  control.addEventListener(type, e => show(type + " group " + e.detail));\n}'
 elif t=='table':
  script='control.rows = [["Pears", 2], ["Limes", 3], ["Apples", 6]];\ncontrol.addEventListener("change", () => {\n  show(control.rows[control.value]?.join(" × ") || "Select a row");\n});'
 elif t=='glass':helper='Press and drag over the glass'
 elif t=='search':
  script='const cities = ["Rome", "Tokyo", "Lima"];\ncontrol.addEventListener("input", () => {\n  const query = control.value.toLowerCase();\n  show(cities.filter(city => city.toLowerCase().includes(query))\n    .join(", ") || "No results");\n});\ncontrol.addEventListener("submit", () => show("Search for " + control.value));'
  helper='Rome, Tokyo, Lima'
 else:
  expr='control.checked ? "On" : "Off"' if t in ['switch','checkbox'] else 'control.value.split("\\n").length + " line(s)"' if t=='textarea' else 'control.value || "Empty"' if t=='field' else 'control.getAttribute("labels").split("|")[control.value] + " · " + control.value' if 'labels=' in markup else '"Value " + control.value'
  script=f'control.addEventListener("{event}", () => {{\n  show({expr});\n}});'
 top=f'''<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>lg-{t} example</title>
<style>
  body {{ margin: 0; font: 14px system-ui; color: #233554; background: #f3f7fe; }}
  lg-surface {{ min-height: {h}px; box-sizing: border-box; padding: 18px; }}
  lg-surface > * {{ max-width: 100%; }}
  output {{ display: block; padding: 12px; text-align: center; overflow-wrap: anywhere; }}
</style>
<script defer src="liquid-glass.js"></script>
<lg-surface {attrs}>
{textwrap.indent(inner,'  ')}
</lg-surface>
<output>{helper}</output>'''
 top+='\n<script>\nwindow.addEventListener("DOMContentLoaded", () => {\n  const surface = document.querySelector("lg-surface");\n  const show = text => document.querySelector("output").textContent = text;\n  surface.addEventListener("lg-error", e => show(e.detail));\n'
 if script:top+='  const control = document.querySelector("#control");\n'+textwrap.indent(script,'  ')+'\n'
 top+='});\n</script>\n</html>'
 if event=='close':top=top.replace('  output {','  lg-surface:has(> [open]) { --lg-keyboard-color: transparent; }\n  output {')
 return top,h+46
def detail(t):
 if t=='surface':return '`lg-ready` signals the first successful paint. `surface.refresh()` recalculates layout. `surface.setBackdrop(imageData)` replaces the pixels.'
 if t in ['switch','checkbox','radio']:return 'Read and write the Boolean `.checked` property. Subscribe to `change` for a committed edit.'
 if t in ['alert','confirm','sheet','cover','popover']:return 'Set `.open = true` to present. Native dismissal resets it. Read `event.detail` in a `close` listener attached directly to the element. '+('The action index starts at 0. No action is `-1`.' if t in ['alert','confirm'] else 'Dismissal returns `-1`.')
 if t in ['push','button']:return 'Listen for `click`. Set `.disabled` while busy and update the text with `.textContent`.'
 if t in ['date','time','search','field','textarea']:return 'Read or set `.value` as a string. Subscribe to `change` for commits. '+('Use `input` for live edits.' if t in ['search','field','textarea'] else 'Keep the stored format separate from any formatted text you display elsewhere.')
 if t in ['progress','slider']:return 'Set numeric `min`, `max` and `value`. '+('Read `.value` on `input` or `change`.' if t=='slider' else 'The progress display is read-only for visitors.')
 if t=='glass':return 'Use `radius`, `frost`, `tint`, `refraction` and `dispersion` to change appearance. The material handles its own contact feedback.'
 if t=='outline':return 'Assign an array of arrays to `.rows`. Row entries are converted to strings. Group indices start at 0.'
 return 'Read the zero-based index from `.value` inside the `change` handler. '+('Set `count` to match the number of pages.' if t=='pages' else 'Supply array data via `.rows`.' if t=='table' else 'Separate `labels` with a vertical bar. The order determines the indices.')

