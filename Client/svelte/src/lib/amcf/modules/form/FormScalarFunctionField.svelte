<script lang="ts">
	import { untrack } from 'svelte';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import * as Select from '$lib/components/ui/select/index.js';
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import ClipboardPaste from '@lucide/svelte/icons/clipboard-paste';
	import FileText from '@lucide/svelte/icons/file-text';
	import GitCompare from '@lucide/svelte/icons/git-compare';
	import RotateCcw from '@lucide/svelte/icons/rotate-ccw';
	import Plus from '@lucide/svelte/icons/plus';
	import Minus from '@lucide/svelte/icons/minus';
	import Crosshair from '@lucide/svelte/icons/crosshair';

	import {
		type ScalarFunctionDeclaration, type ScalarFunctionPoint, type ScalarFunctionValidation,
		parseScalarFunctionJSON, scalarfunctionToJSON, validateScalarFunction, evaluateScalarFunction, isInvertible, evaluateInverse,
		parsePastedTable, parseNumberText, formatNumber, niceTicks, SCALARFUNCTION_MAXPOINTS, SCALARFUNCTION_DEFAULTMINPOINTS
	} from './scalarfunction';

	interface ScalarFunctionVersion {
		uuid: string;
		version: number;
		name: string;
		timestamp: string;
		active: boolean;
		points: ScalarFunctionPoint[];
	}

	type Row = { id: number; x: string; y: string };

	let {
		app,
		entity,
		value,
		readonly = false,
		disabled = false,
		remotevalue = undefined,
		onchange
	}: {
		app: any;
		entity: any;
		value: string;
		readonly?: boolean;
		disabled?: boolean;
		/** Last saved value; defaults to entity.dataObject.remotevalue, which is not reactive on its own. */
		remotevalue?: string;
		onchange: (v: string) => void;
	} = $props();

	const decl: Partial<ScalarFunctionDeclaration> = $derived(entity?.scalarfunction ?? {});
	const editable = $derived(!readonly && !disabled);
	const minPoints = $derived(typeof decl.minpoints === 'number' ? decl.minpoints : SCALARFUNCTION_DEFAULTMINPOINTS);
	const maxPoints = $derived(typeof decl.maxpoints === 'number' ? decl.maxpoints : SCALARFUNCTION_MAXPOINTS);
	const xLabel = $derived(axisLabel(decl.xcaption, decl.xunit, 'x'));
	const yLabel = $derived(axisLabel(decl.ycaption, decl.yunit, 'y'));

	let rows: Row[] = $state([]);
	let seedError = $state('');
	let selected = $state<number | null>(null);
	let nextRowId = 0;
	// Last value seeded from or emitted to the parent; the table is only re-seeded when value moves away from it.
	let lastValue: string | null = null;
	const rowEls: (HTMLTableRowElement | null)[] = [];

	let importNote = $state('');
	let importError = $state('');
	let pasteOpen = $state(false);
	let pasteText = $state('');
	let pasteError = $state('');
	let csvInput = $state<HTMLInputElement | null>(null);

	let history = $state<ScalarFunctionVersion[] | null>(null);
	let historyLoading = $state(false);
	let compareShown = $state(false);
	let compareUuid = $state('none');
	let compareError = $state('');

	let inverseYText = $state('');
	let forwardXText = $state('');
	let measureError = $state('');

	let chartWidth = $state(600);
	const chartHeight = 240;
	const margin = { left: 60, right: 16, top: 12, bottom: 42 };

	function axisLabel (caption: string | undefined, unit: string | undefined, fallback: string): string {
		const c = caption || fallback;
		return unit ? `${c} (${unit})` : c;
	}

	function cellText (v: number): string {
		return Number.isFinite(v) ? String(Number(v.toPrecision(12))) : '';
	}

	function seed (v: string) {
		lastValue = v;
		try {
			rows = parseScalarFunctionJSON(v).map((p) => ({ id: nextRowId++, x: String(p[0]), y: String(p[1]) }));
			seedError = '';
		} catch (err) {
			rows = [];
			seedError = err instanceof Error ? err.message : String(err);
		}
		if (selected !== null && selected >= rows.length) selected = null;
	}

	$effect.pre(() => {
		const v = String(value ?? '');
		if (v === lastValue) return;
		untrack(() => seed(v));
	});

	const parsed = $derived.by(() => {
		const points: ScalarFunctionPoint[] = [];
		const cellErrors = new Map<number, string>();
		rows.forEach((row, i) => {
			const x = parseNumberText(row.x);
			const y = parseNumberText(row.y);
			if (x === null) cellErrors.set(i, `point ${i + 1}: x is not a number`);
			else if (y === null) cellErrors.set(i, `point ${i + 1}: y is not a number`);
			points.push([x ?? NaN, y ?? NaN]);
		});
		return { points, cellErrors, complete: cellErrors.size === 0 };
	});

	const validation: ScalarFunctionValidation = $derived.by(() => {
		if (seedError) return { valid: false, message: seedError, rowErrors: new Map<number, string>() };
		const result = validateScalarFunction(parsed.points, decl);
		if (parsed.complete) return result;
		const firstCellError = parsed.cellErrors.values().next().value ?? '';
		return { valid: false, message: firstCellError, rowErrors: new Map([...result.rowErrors, ...parsed.cellErrors]) };
	});

	const invertible = $derived(validation.valid && isInvertible(parsed.points, decl));

	const monotonicityWords: Record<string, string> = {
		increasing: 'increasing',
		strictlyincreasing: 'strictly increasing',
		decreasing: 'decreasing',
		strictlydecreasing: 'strictly decreasing'
	};

	const validText = $derived.by(() => {
		const pts = parsed.points;
		if (pts.length === 0) return '';
		const parts: string[] = [];
		const words = monotonicityWords[decl.monotonicity ?? 'none'];
		if (words) parts.push(words);
		parts.push(`${pts.length} point${pts.length === 1 ? '' : 's'}`);
		parts.push(`domain ${formatNumber(pts[0][0])}–${formatNumber(pts[pts.length - 1][0])}${decl.xunit ? ` ${decl.xunit}` : ''}`);
		return `Valid: ${parts.join(', ')}`;
	});

	const savedValue = $derived.by(() => {
		value;
		return remotevalue ?? entity?.dataObject?.remotevalue;
	});
	const isModified = $derived(savedValue !== undefined && savedValue !== null && String(value ?? '') !== String(savedValue));

	function emit () {
		if (!parsed.complete) return;
		const json = scalarfunctionToJSON(parsed.points);
		if (json === lastValue) return;
		lastValue = json;
		onchange(json);
	}

	function selectRow (i: number, scroll: boolean) {
		if (disabled) return;
		selected = i;
		if (scroll) rowEls[i]?.scrollIntoView({ block: 'nearest' });
	}

	function onCellInput (i: number, column: 'x' | 'y', e: Event) {
		rows[i][column] = (e.target as HTMLInputElement).value;
	}

	function onCellKeydown (e: KeyboardEvent) {
		if (e.key === 'Enter') emit();
	}

	const canAdd = $derived(editable && !decl.fixedx && rows.length < maxPoints);
	const canRemove = $derived(editable && !decl.fixedx && selected !== null && rows.length > minPoints);

	function addRow () {
		if (!canAdd) return;
		const pts = parsed.points;
		const n = rows.length;
		const at = selected !== null ? selected + 1 : n;
		let x: number;
		let y: number;
		if (n === 0) {
			x = decl.xmin ?? 0;
			y = decl.ymin ?? 0;
		} else if (at >= n) {
			const last = pts[n - 1];
			const step = n >= 2 ? last[0] - pts[n - 2][0] : 1;
			x = last[0] + (Number.isFinite(step) && step > 0 ? step : 1);
			if (typeof decl.xmax === 'number' && x > decl.xmax && last[0] < decl.xmax) x = decl.xmax;
			y = last[1];
		} else {
			x = (pts[at - 1][0] + pts[at][0]) / 2;
			y = (pts[at - 1][1] + pts[at][1]) / 2;
		}
		rows.splice(at, 0, { id: nextRowId++, x: cellText(x), y: cellText(y) });
		selected = at;
		emit();
	}

	function removeRow () {
		if (!canRemove || selected === null) return;
		rows.splice(selected, 1);
		selected = rows.length === 0 ? null : Math.min(selected, rows.length - 1);
		emit();
	}

	function fixedXValues (): number[] | null {
		if (!decl.fixedx || !Array.isArray(decl.defaultpoints) || decl.defaultpoints.length === 0) return null;
		return decl.defaultpoints.map((p) => p[0]);
	}

	function applyText (text: string, source: string): string {
		const result = parsePastedTable(text, fixedXValues());
		if ('error' in result) return result.error;
		const check = validateScalarFunction(result.points, decl);
		rows = result.points.map((p) => ({ id: nextRowId++, x: String(p[0]), y: String(p[1]) }));
		seedError = '';
		selected = null;
		importError = '';
		importNote = `${source} ${result.points.length} point${result.points.length === 1 ? '' : 's'}${check.valid ? '.' : ', see the validation message below.'}`;
		emit();
		return '';
	}

	async function onPaste () {
		importNote = '';
		importError = '';
		if (navigator.clipboard?.readText) {
			try {
				const text = await navigator.clipboard.readText();
				if (text.trim() !== '') {
					const error = applyText(text, 'Pasted');
					if (error) importError = `Paste: ${error}`;
					return;
				}
			} catch {
				// Clipboard access denied or unavailable (e.g. plain http): fall back to manual pasting.
			}
		}
		pasteText = '';
		pasteError = '';
		pasteOpen = true;
	}

	function onPasteDialogApply () {
		const error = applyText(pasteText, 'Pasted');
		if (error) {
			pasteError = error;
			return;
		}
		pasteOpen = false;
	}

	async function onCsvSelected (e: Event) {
		const input = e.target as HTMLInputElement;
		const file = input.files?.[0];
		input.value = '';
		if (!file) return;
		importNote = '';
		importError = '';
		try {
			const error = applyText(await file.text(), `Imported ${file.name}:`);
			if (error) importError = `${file.name}: ${error}`;
		} catch (err) {
			importError = `${file.name}: ${err instanceof Error ? err.message : String(err)}`;
		}
	}

	function onReset () {
		const remote = String(savedValue ?? '');
		seed(remote);
		importNote = '';
		importError = '';
		onchange(remote);
	}

	const canCompare = $derived(!!(entity?.configschema && entity?.configpath) && !disabled);

	async function onCompare () {
		compareShown = true;
		if (history || historyLoading) return;
		historyLoading = true;
		compareError = '';
		try {
			const result = await app.retrieveMachineConfigurationScalarFunctionHistory(entity.configschema, entity.configpath);
			history = Array.isArray(result?.versions) ? result.versions : [];
		} catch (err) {
			compareError = app.extractErrorMessage(err);
		} finally {
			historyLoading = false;
		}
	}

	function versionLabel (v: ScalarFunctionVersion): string {
		return `v${v.version}${v.name ? ` · ${v.name}` : ''}${v.active ? ' (active)' : ''}`;
	}

	const compareVersion = $derived(history?.find((v) => v.uuid === compareUuid) ?? null);
	const comparePoints: ScalarFunctionPoint[] | null = $derived(
		compareVersion && Array.isArray(compareVersion.points)
			? compareVersion.points.filter((p) => Array.isArray(p) && Number.isFinite(p[0]) && Number.isFinite(p[1]))
			: null
	);

	function onMeasure (i: number) {
		const x = parsed.points[i]?.[0];
		if (!entity?.measureevent || !Number.isFinite(x)) return;
		measureError = '';
		try {
			app.triggerUIEvent(entity.measureevent, entity.uuid, { [entity.uuid]: String(x) });
		} catch (err) {
			measureError = app.extractErrorMessage(err);
		}
	}

	// Chart geometry

	const chartPoints = $derived(
		parsed.points
			.map((p, i) => ({ x: p[0], y: p[1], i }))
			.filter((p) => Number.isFinite(p.x) && Number.isFinite(p.y))
	);

	function axisRange (values: number[], lower: number | undefined, upper: number | undefined): [number, number] {
		let min = values.length > 0 ? Math.min(...values) : 0;
		let max = values.length > 0 ? Math.max(...values) : 1;
		if (min === max) {
			const delta = Math.abs(min) * 0.1 || 1;
			min -= delta;
			max += delta;
		}
		const pad = (max - min) * 0.05;
		// Declared limits define the range, but points outside stay visible so they can be corrected.
		let low = typeof lower === 'number' ? Math.min(lower, min) : min - pad;
		let high = typeof upper === 'number' ? Math.max(upper, max) : max + pad;
		if (!(high > low)) high = low + 1;
		return [low, high];
	}

	const xRange = $derived(axisRange(
		[...chartPoints.map((p) => p.x), ...(comparePoints ?? []).map((p) => p[0])], decl.xmin, decl.xmax));
	const yRange = $derived(axisRange(
		[...chartPoints.map((p) => p.y), ...(comparePoints ?? []).map((p) => p[1])], decl.ymin, decl.ymax));

	const plotWidth = $derived(Math.max(40, chartWidth - margin.left - margin.right));
	const plotHeight = chartHeight - margin.top - margin.bottom;

	function sx (x: number): number {
		return margin.left + ((x - xRange[0]) / (xRange[1] - xRange[0])) * plotWidth;
	}

	function sy (y: number): number {
		return margin.top + plotHeight - ((y - yRange[0]) / (yRange[1] - yRange[0])) * plotHeight;
	}

	const xTicks = $derived(niceTicks(xRange[0], xRange[1], 5));
	const yTicks = $derived(niceTicks(yRange[0], yRange[1], 5));
	const isStep = $derived(decl.interpolation === 'step');

	function segmentPath (a: { x: number; y: number }, b: { x: number; y: number }): string {
		if (isStep) return `M${sx(a.x)},${sy(a.y)}H${sx(b.x)}V${sy(b.y)}`;
		return `M${sx(a.x)},${sy(a.y)}L${sx(b.x)},${sy(b.y)}`;
	}

	const segments = $derived(
		chartPoints.slice(1).map((b, k) => ({
			key: `${chartPoints[k].i}-${b.i}`,
			d: segmentPath(chartPoints[k], b),
			invalid: validation.rowErrors.has(b.i)
		}))
	);

	const comparePath = $derived.by(() => {
		if (!comparePoints || comparePoints.length === 0) return '';
		let d = `M${sx(comparePoints[0][0])},${sy(comparePoints[0][1])}`;
		for (let k = 1; k < comparePoints.length; k++) {
			const [x, y] = comparePoints[k];
			d += isStep ? `H${sx(x)}V${sy(y)}` : `L${sx(x)},${sy(y)}`;
		}
		return d;
	});

	const inverseResult = $derived.by(() => {
		const y = parseNumberText(inverseYText);
		return y === null ? NaN : evaluateInverse(parsed.points, decl, y);
	});

	const forwardResult = $derived.by(() => {
		const x = parseNumberText(forwardXText);
		return x === null ? NaN : evaluateScalarFunction(parsed.points, decl, x);
	});

	function slopeText (i: number): string {
		if (i === 0) return '';
		const [x0, y0] = parsed.points[i - 1];
		const [x1, y1] = parsed.points[i];
		const dx = x1 - x0;
		return dx !== 0 && Number.isFinite(dx) ? formatNumber((y1 - y0) / dx) : '–';
	}

	function compareDeltaText (i: number): string {
		if (!comparePoints || comparePoints.length === 0) return '';
		const [x, y] = parsed.points[i];
		const reference = evaluateScalarFunction(comparePoints, decl, x);
		return Number.isFinite(y) && Number.isFinite(reference) ? formatNumber(y - reference) : '–';
	}
</script>

<div class={['flex flex-col gap-2', { 'opacity-60': disabled }]} aria-disabled={disabled}>
	<!-- toolbar -->
	<div class="flex flex-wrap items-center gap-1.5">
		{#if editable}
			<Button variant="outline" size="sm" onclick={onPaste}>
				<ClipboardPaste />
				Paste
			</Button>
			<Button variant="outline" size="sm" onclick={() => csvInput?.click()}>
				<FileText />
				CSV…
			</Button>
			<input
				bind:this={csvInput}
				type="file"
				accept=".csv,.txt,text/csv,text/plain"
				class="hidden"
				aria-label="Import scalar function from CSV file"
				onchange={onCsvSelected}
			/>
		{/if}
		{#if canCompare}
			{#if !compareShown}
				<Button variant="outline" size="sm" onclick={onCompare}>
					<GitCompare />
					Compare…
				</Button>
			{:else}
				<div class="flex items-center gap-1.5">
					<span class="text-sm text-muted-foreground">Compare with</span>
					<Select.Root type="single" bind:value={compareUuid} disabled={historyLoading || !history}>
						<Select.Trigger class="h-8 min-w-[12rem] text-sm" aria-label="Compare with saved version">
							{historyLoading ? 'Loading…' : compareVersion ? versionLabel(compareVersion) : 'None'}
						</Select.Trigger>
						<Select.Content>
							<Select.Item value="none">None</Select.Item>
							{#each history ?? [] as version (version.uuid)}
								<Select.Item value={version.uuid}>{versionLabel(version)}</Select.Item>
							{/each}
						</Select.Content>
					</Select.Root>
					{#if compareError}
						<Button variant="ghost" size="sm" onclick={onCompare}>Retry</Button>
					{/if}
				</div>
			{/if}
		{/if}
		{#if editable}
			<Button variant="outline" size="sm" onclick={onReset} disabled={!isModified}>
				<RotateCcw />
				Reset
			</Button>
		{/if}
	</div>
	{#if importError}
		<p class="text-xs text-red-600">{importError}</p>
	{:else if importNote}
		<p class="text-xs text-muted-foreground">{importNote}</p>
	{/if}
	{#if compareError}
		<p class="text-xs text-red-600">{compareError}</p>
	{:else if compareShown && history && history.length === 0}
		<p class="text-xs text-muted-foreground">No saved versions of this scalar function yet.</p>
	{/if}

	<!-- chart -->
	<div class="w-full rounded-md border bg-background" bind:clientWidth={chartWidth}>
		<svg width={chartWidth} height={chartHeight} class="block select-none" role="img" aria-label="Scalar function chart: {yLabel} over {xLabel}">
			{#each yTicks as tick (tick)}
				<line x1={margin.left} x2={margin.left + plotWidth} y1={sy(tick)} y2={sy(tick)} class="stroke-border" stroke-width="1" />
				<text x={margin.left - 6} y={sy(tick)} text-anchor="end" dominant-baseline="middle" class="fill-muted-foreground text-[10px] tabular-nums">{formatNumber(tick)}</text>
			{/each}
			{#each xTicks as tick (tick)}
				<line x1={sx(tick)} x2={sx(tick)} y1={margin.top} y2={margin.top + plotHeight} class="stroke-border" stroke-width="1" />
				<text x={sx(tick)} y={margin.top + plotHeight + 14} text-anchor="middle" class="fill-muted-foreground text-[10px] tabular-nums">{formatNumber(tick)}</text>
			{/each}
			<rect x={margin.left} y={margin.top} width={plotWidth} height={plotHeight} fill="none" class="stroke-muted-foreground/40" stroke-width="1" />
			<text x={margin.left + plotWidth / 2} y={chartHeight - 6} text-anchor="middle" class="fill-muted-foreground text-[11px]">{xLabel}</text>
			<text
				x={0}
				y={0}
				transform="translate(12,{margin.top + plotHeight / 2}) rotate(-90)"
				text-anchor="middle"
				class="fill-muted-foreground text-[11px]"
			>{yLabel}</text>

			{#if comparePath}
				<path d={comparePath} fill="none" class="stroke-muted-foreground" stroke-width="1.5" stroke-dasharray="5 4" />
			{/if}

			{#each segments as segment (segment.key)}
				<path d={segment.d} fill="none" class={segment.invalid ? 'stroke-red-600' : 'stroke-primary'} stroke-width="2" />
			{/each}

			{#each chartPoints as point (point.i)}
				{@const invalid = validation.rowErrors.has(point.i)}
				{@const isSelected = selected === point.i}
				<circle
					cx={sx(point.x)}
					cy={sy(point.y)}
					r={isSelected ? 6 : 3.5}
					class="{invalid ? 'fill-red-600' : 'fill-primary'} {isSelected ? 'stroke-foreground' : 'stroke-background'}"
					stroke-width={isSelected ? 2 : 1}
				/>
				<circle
					cx={sx(point.x)}
					cy={sy(point.y)}
					r="9"
					fill="transparent"
					role="button"
					tabindex="-1"
					aria-label="Select point {point.i + 1}"
					class={disabled ? '' : 'cursor-pointer'}
					onclick={() => selectRow(point.i, true)}
					onkeydown={(e: KeyboardEvent) => { if (e.key === 'Enter' || e.key === ' ') selectRow(point.i, true); }}
				>
					<title>{validation.rowErrors.get(point.i) ?? `point ${point.i + 1}: ${formatNumber(point.y)} at ${formatNumber(point.x)}`}</title>
				</circle>
			{/each}
		</svg>
	</div>

	<!-- status -->
	{#if validation.valid}
		<p class="text-xs text-green-600">{validText}</p>
	{:else}
		<p class="text-xs text-red-600">{validation.message}</p>
	{/if}

	{#if entity?.showinverse && invertible}
		<div class="flex flex-wrap items-center gap-x-4 gap-y-1 text-sm">
			<div class="flex items-center gap-1.5">
				<span class="text-xs text-muted-foreground">y</span>
				<Input
					class="h-8 w-24 text-sm tabular-nums"
					value={inverseYText}
					disabled={disabled}
					aria-label="{yLabel} to look up the matching {xLabel}"
					oninput={(e: Event) => { inverseYText = (e.target as HTMLInputElement).value; }}
				/>
				{#if decl.yunit}<span class="text-xs text-muted-foreground">{decl.yunit}</span>{/if}
				<span class="text-xs text-muted-foreground">→ x =</span>
				<span class="tabular-nums">{inverseYText.trim() ? formatNumber(inverseResult) : ''}</span>
				{#if decl.xunit}<span class="text-xs text-muted-foreground">{decl.xunit}</span>{/if}
			</div>
			<div class="flex items-center gap-1.5">
				<span class="text-xs text-muted-foreground">x</span>
				<Input
					class="h-8 w-24 text-sm tabular-nums"
					value={forwardXText}
					disabled={disabled}
					aria-label="{xLabel} to look up the matching {yLabel}"
					oninput={(e: Event) => { forwardXText = (e.target as HTMLInputElement).value; }}
				/>
				{#if decl.xunit}<span class="text-xs text-muted-foreground">{decl.xunit}</span>{/if}
				<span class="text-xs text-muted-foreground">→ y =</span>
				<span class="tabular-nums">{forwardXText.trim() ? formatNumber(forwardResult) : ''}</span>
				{#if decl.yunit}<span class="text-xs text-muted-foreground">{decl.yunit}</span>{/if}
			</div>
		</div>
	{/if}

	<!-- table -->
	<div class="max-h-72 overflow-auto rounded-md border">
		<table class="w-full text-sm">
			<thead class="sticky top-0 z-10 bg-muted text-xs text-muted-foreground">
				<tr>
					<th class="w-10 px-2 py-1.5 text-left font-medium">#</th>
					<th class="px-2 py-1.5 text-left font-medium">{xLabel}</th>
					<th class="px-2 py-1.5 text-left font-medium">{yLabel}</th>
					<th class="px-2 py-1.5 text-right font-medium" title="Slope to the previous point">Δy/Δx</th>
					{#if comparePoints && compareVersion}
						<th class="px-2 py-1.5 text-right font-medium" title="Difference of y to the compared version at the same x">Δy to v{compareVersion.version}</th>
					{/if}
					{#if entity?.measureevent && editable}
						<th class="w-24 px-2 py-1.5"><span class="sr-only">Actions</span></th>
					{/if}
				</tr>
			</thead>
			<tbody>
				{#each rows as row, i (row.id)}
					{@const rowError = validation.rowErrors.get(i)}
					<tr
						bind:this={rowEls[i]}
						title={rowError}
						class="border-t {rowError ? 'bg-red-50 dark:bg-red-950/40' : ''} {selected === i ? 'outline-2 -outline-offset-2 outline-primary' : ''}"
					>
						<td class="px-1 py-0.5">
							<button
								type="button"
								class="w-full rounded px-1 py-1 text-left text-xs tabular-nums text-muted-foreground hover:bg-accent disabled:cursor-default"
								disabled={disabled}
								aria-label="Select point {i + 1}"
								onclick={() => selectRow(i, false)}
							>{i + 1}</button>
						</td>
						<td class="px-1 py-0.5">
							{#if editable && !decl.fixedx}
								<Input
									class="h-7 text-sm tabular-nums"
									value={row.x}
									aria-label="Point {i + 1}: {xLabel}"
									aria-invalid={parseNumberText(row.x) === null}
									onfocus={() => selectRow(i, false)}
									oninput={(e: Event) => onCellInput(i, 'x', e)}
									onchange={emit}
									onkeydown={onCellKeydown}
								/>
							{:else}
								<span class="px-2 tabular-nums">{row.x}</span>
							{/if}
						</td>
						<td class="px-1 py-0.5">
							{#if editable}
								<Input
									class="h-7 text-sm tabular-nums"
									value={row.y}
									aria-label="Point {i + 1}: {yLabel}"
									aria-invalid={parseNumberText(row.y) === null}
									onfocus={() => selectRow(i, false)}
									oninput={(e: Event) => onCellInput(i, 'y', e)}
									onchange={emit}
									onkeydown={onCellKeydown}
								/>
							{:else}
								<span class="px-2 tabular-nums">{row.y}</span>
							{/if}
						</td>
						<td class="px-2 py-0.5 text-right text-xs tabular-nums text-muted-foreground">{slopeText(i)}</td>
						{#if comparePoints && compareVersion}
							<td class="px-2 py-0.5 text-right text-xs tabular-nums">{compareDeltaText(i)}</td>
						{/if}
						{#if entity?.measureevent && editable}
							<td class="px-1 py-0.5 text-right">
								{#if selected === i && Number.isFinite(parsed.points[i]?.[0])}
									<Button variant="outline" size="sm" class="h-7" onclick={() => onMeasure(i)}>
										<Crosshair />
										Measure
									</Button>
								{/if}
							</td>
						{/if}
					</tr>
				{:else}
					<tr>
						<td colspan="6" class="px-2 py-3 text-center text-xs text-muted-foreground">No points</td>
					</tr>
				{/each}
			</tbody>
		</table>
	</div>
	{#if measureError}
		<p class="text-xs text-red-600">{measureError}</p>
	{/if}

	{#if editable && !decl.fixedx}
		<div class="flex items-center gap-1.5">
			<Button variant="outline" size="sm" onclick={addRow} disabled={!canAdd}>
				<Plus />
				{selected !== null ? 'Add row after selected' : 'Add row'}
			</Button>
			<Button variant="outline" size="sm" onclick={removeRow} disabled={!canRemove}>
				<Minus />
				Remove row
			</Button>
			<span class="text-xs text-muted-foreground">{minPoints}–{maxPoints} points</span>
		</div>
	{/if}
</div>

<Dialog.Root bind:open={pasteOpen}>
	<Dialog.Content class="sm:max-w-lg">
		<Dialog.Header>
			<Dialog.Title>Paste scalar function points</Dialog.Title>
			<Dialog.Description>
				Paste rows from a spreadsheet, CSV file or measurement export: x and y per row{decl.fixedx ? ', or one column of y values for the fixed set points' : ''}. The current table is replaced.
			</Dialog.Description>
		</Dialog.Header>
		<textarea
			class="flex min-h-[160px] w-full rounded-md border border-input bg-background px-3 py-2 font-mono text-sm focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
			aria-label="Scalar function points to paste"
			bind:value={pasteText}
		></textarea>
		{#if pasteError}
			<p class="text-xs text-red-600">{pasteError}</p>
		{/if}
		<Dialog.Footer>
			<Button variant="outline" onclick={() => (pasteOpen = false)}>Cancel</Button>
			<Button onclick={onPasteDialogApply} disabled={pasteText.trim() === ''}>Replace table</Button>
		</Dialog.Footer>
	</Dialog.Content>
</Dialog.Root>
