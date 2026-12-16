#include "extensions/builtin_extensions.hpp"

namespace hela::ext::builtin {

std::vector<ExtensionManifest> builtinFrameworkManifests() {
    std::vector<ExtensionManifest> out;

    out.push_back(manifest(
        "hela.react", "React", "Frontend",
        "React JSX hooks, components and state snippets; detects React projects via package.json.", 20,
        {},
        {
            snippet("javascript", "rfc", "React function component",
                    "export function ${1:Name}({ ${2:props} }) {\n    return (\n        <${3:div}>${4}</${3:div}>\n    );\n}\n"),
            snippet("typescript", "rfc", "React TSX component",
                    "type ${1:Name}Props = {\n    ${2:title: string};\n};\n\nexport function ${1:Name}({ ${2:title} }: ${1:Name}Props) {\n    return <${3:div}>${2:title}</${3:div}>;\n}\n"),
            snippet("javascript", "usestate", "useState hook",
                    "const [${1:value}, set${2:Value}] = useState(${3:initial});\n"),
            snippet("javascript", "useeffect", "useEffect hook",
                    "useEffect(() => {\n    ${1}\n    return () => {\n        ${2}\n    };\n}, [${3:deps}]);\n"),
            snippet("typescript", "usecontext", "useContext hook",
                    "const ${1:value} = useContext(${2:Context});\n"),
            snippet("typescript", "hook", "custom hook",
                    "export function use${1:Name}(): ${2:string} {\n    const [value, setValue] = useState(${3:\"\"});\n    return value;\n}\n"),
            snippet("typescript", "slice", "Redux Toolkit slice",
                    "const ${1:name}Slice = createSlice({\n    name: '${2:name}',\n    initialState: { value: ${3:0} },\n    reducers: {\n        increment(state) {\n            state.value += 1;\n        },\n    },\n});\n\nexport const { increment } = ${1:name}Slice.actions;\nexport default ${1:name}Slice.reducer;\n"),
        },
        {detect("package.json", {"\"react\""})}));

    out.push_back(manifest(
        "hela.angular", "Angular", "Frontend",
        "Angular standalone components, services, routing and template snippets.", 20,
        {},
        {
            snippet("typescript", "component", "Angular component",
                    "import { Component } from '@angular/core';\n\n@Component({\n    selector: 'app-${1:name}',\n    standalone: true,\n    template: `\n        <section>${2:content}</section>\n    `,\n})\nexport class ${3:Name}Component {\n    ${4}\n}\n"),
            snippet("typescript", "injectable", "Injectable service",
                    "import { Injectable, inject } from '@angular/core';\n\n@Injectable({ providedIn: 'root' })\nexport class ${1:Name}Service {\n    private readonly http = inject(HttpClient);\n\n    ${2}\n}\n"),
            snippet("typescript", "signal", "Angular signal",
                    "readonly ${1:count} = signal(${2:0});\nreadonly doubled = computed(() => this.${1:count}() * 2);\n"),
            snippet("typescript", "route", "Angular route",
                    "{ path: '${1:path}', loadComponent: () => import('./${2:component}').then(m => m.${3:Name}Component) },\n"),
            snippet("html", "template", "Angular template",
                    "<section class=\"${1:container}\">\n    @if (${2:loading}) {\n        <p>Loading...</p>\n    } @else {\n        ${3}\n    }\n</section>\n"),
        },
        {detect("angular.json"), detect("package.json", {"\"@angular/core\""})}));

    out.push_back(manifest(
        "hela.vue", "Vue.js", "Frontend",
        "Vue Single File Component syntax, Volar language server, Composition API snippets and project detection.", 20,
        {language("vue", "Vue", {".vue"}, {}, "vue", {}, {}, {"vue-language-server"})},
        {
            snippet("vue", "sfc", "SFC script setup",
                    "<script setup lang=\"ts\">\nimport { ref } from 'vue';\n\nconst ${1:count} = ref(${2:0});\n</script>\n\n<template>\n    <div>${3:{{ ${1:count} }}}</div>\n</template>\n\n<style scoped>\n${4}\n</style>\n"),
            snippet("vue", "composable", "composable",
                    "import { ref } from 'vue';\n\nexport function use${1:Name}() {\n    const ${2:value} = ref(${3:null});\n    return { ${2:value} };\n}\n"),
            snippet("vue", "emit", "defineEmits", "const emit = defineEmits<{ (e: '${1:change}', value: ${2:string}): void }>();\n"),
        },
        {detect("package.json", {"\"vue\""}), detect("vite.config.*", {"vue"})}));
    out.push_back(manifest(
        "hela.svelte", "Svelte / SvelteKit", "Frontend",
        "Svelte component syntax, Svelte Language Server, runes snippets and project detection.", 20,
        {language("svelte", "Svelte", {".svelte"}, {}, "svelte", {}, {}, {"svelte-language-server"})},
        {
            snippet("svelte", "component", "Svelte component",
                    "<script lang=\"ts\">\n    let ${1:count} = $state(${2:0});\n</script>\n\n<button onclick={() => ${1:count}++}>\n    ${3:Clicked} {${1:count}}\n</button>\n\n<style>\n    ${4}\n</style>\n"),
            snippet("svelte", "load", "SvelteKit load",
                    "export async function load({ params, fetch }) {\n    const response = await fetch(`/api/${params.id}`);\n    return { ${1:item}: await response.json() };\n}\n"),
        },
        {detect("package.json", {"\"svelte\"", "\"@sveltejs/kit\""}), detect("svelte.config.*")}));

    out.push_back(manifest(
        "hela.astro", "Astro", "Frontend",
        "Astro component syntax, Astro Language Server, islands snippets and project detection.", 20,
        {language("astro", "Astro", {".astro"}, {}, "astro", {}, {}, {"astro-ls"})},
        {
            snippet("astro", "component", "Astro component",
                    "---\nconst ${1:title} = '${2:Astro}';\n---\n\n<main>\n    <h1>{${1:title}}</h1>\n    <slot />\n</main>\n"),
            snippet("astro", "page", "Astro page",
                    "---\nimport Layout from '../layouts/Layout.astro';\n---\n\n<Layout title=\"${1:Page}\">\n    ${2}\n</Layout>\n"),
        },
        {detect("astro.config.*"), detect("package.json", {"\"astro\""})}));

    out.push_back(manifest(
        "hela.nextjs", "Next.js", "Frontend",
        "Next.js App Router pages, layouts, server actions and route handler snippets.", 20,
        {},
        {
            snippet("typescript", "page", "Next.js page",
                    "export default function ${1:Page}() {\n    return (\n        <main>\n            <h1>${2:Title}</h1>\n        </main>\n    );\n}\n"),
            snippet("typescript", "layout", "Next.js layout",
                    "export default function RootLayout({ children }: { children: React.ReactNode }) {\n    return (\n        <html lang=\"en\">\n            <body>{children}</body>\n        </html>\n    );\n}\n"),
            snippet("typescript", "client", "use client component",
                    "'use client';\n\nimport { useState } from 'react';\n\nexport function ${1:Component}() {\n    const [${2:state}, set${3:State}] = useState(${4:null});\n    return <div>${5}</div>;\n}\n"),
            snippet("typescript", "action", "server action",
                    "'use server';\n\nexport async function ${1:save}(formData: FormData) {\n    ${2}\n}\n"),
            snippet("typescript", "route", "route handler",
                    "import { NextResponse } from 'next/server';\n\nexport async function GET() {\n    return NextResponse.json({ ${1:ok}: true });\n}\n"),
        },
        {detect("next.config.*"), detect("package.json", {"\"next\""})}));

    out.push_back(manifest(
        "hela.nuxt", "Nuxt", "Frontend",
        "Nuxt pages, composables, server routes and config snippets.", 20,
        {},
        {
            snippet("vue", "page", "Nuxt page",
                    "<script setup lang=\"ts\">\nuseHead({ title: '${1:Page}' });\n</script>\n\n<template>\n    <main>${2}</main>\n</template>\n"),
            snippet("typescript", "server", "Nuxt server route",
                    "export default defineEventHandler(async (event) => {\n    return { ${1:ok}: true };\n});\n"),
            snippet("typescript", "composable", "Nuxt composable",
                    "export function use${1:Name}() {\n    const ${2:value} = ref(${3:null});\n    return { ${2:value} };\n}\n"),
        },
        {detect("nuxt.config.*"), detect("package.json", {"\"nuxt\""})}));

    out.push_back(manifest(
        "hela.vite", "Vite", "Frontend",
        "Vite config, plugin and environment snippets; detects Vite projects.", 20,
        {},
        {
            snippet("typescript", "config", "vite.config.ts",
                    "import { defineConfig } from 'vite';\nimport ${1:react} from '@vitejs/plugin-${1:react}';\n\nexport default defineConfig({\n    plugins: [${1:react}()],\n    server: { port: ${2:5173} },\n});\n"),
            snippet("typescript", "plugin", "Vite plugin",
                    "export default function ${1:name}(): Plugin {\n    return {\n        name: '${2:vite-plugin-name}',\n        transform(code, id) {\n            ${3:return code;}\n        },\n    };\n}\n"),
        },
        {detect("vite.config.*"), detect("package.json", {"\"vite\""})}));

    out.push_back(manifest(
        "hela.tailwind", "Tailwind CSS", "Frontend",
        "Tailwind configuration and utility-first markup snippets; detects Tailwind projects.", 20,
        {},
        {
            snippet("html", "btn", "Tailwind button",
                    "<button class=\"rounded-lg bg-${1:gold-500} px-4 py-2 font-semibold text-${2:slate-900} hover:bg-${1:gold-400}\">\n    ${3:Action}\n</button>\n"),
            snippet("css", "tailwind", "Tailwind entry",
                    "@import \"tailwindcss\";\n\n@theme {\n    --color-${1:brand}: ${2:#E9B44C};\n}\n"),
            snippet("typescript", "config", "tailwind.config.ts",
                    "import type { Config } from 'tailwindcss';\n\nexport default {\n    content: ['./src/**/*.{html,js,ts,jsx,tsx,vue,svelte}'],\n    theme: { extend: {} },\n    plugins: [],\n} satisfies Config;\n"),
        },
        {detect("tailwind.config.*"), detect("package.json", {"tailwindcss"})}));
    out.push_back(manifest(
        "hela.electron", "Electron", "Frontend",
        "Electron main/preload/IPC snippets and project detection.", 20,
        {},
        {
            snippet("javascript", "main", "Electron main process",
                    "const { app, BrowserWindow } = require('electron');\n\nfunction createWindow() {\n    const win = new BrowserWindow({ width: ${1:1200}, height: ${2:800} });\n    win.loadFile('${3:index.html}');\n}\n\napp.whenReady().then(createWindow);\n"),
            snippet("typescript", "ipc", "IPC handler",
                    "ipcMain.handle('${1:channel}', async (_event, payload) => {\n    return ${2:payload};\n});\n"),
            snippet("typescript", "preload", "preload bridge",
                    "const { contextBridge, ipcRenderer } = require('electron');\n\ncontextBridge.exposeInMainWorld('${1:api}', {\n    invoke: (channel: string, payload?: unknown) => ipcRenderer.invoke(channel, payload),\n});\n"),
        },
        {detect("package.json", {"\"electron\""})}));

    out.push_back(manifest(
        "hela.reactnative", "React Native / Expo", "Mobile",
        "React Native styles, navigation and component snippets with project detection.", 20,
        {},
        {
            snippet("typescript", "component", "React Native screen",
                    "import { View, Text, StyleSheet } from 'react-native';\n\nexport function ${1:Screen}() {\n    return (\n        <View style={styles.container}>\n            <Text>${2:Hello, Helheim}</Text>\n        </View>\n    );\n}\n\nconst styles = StyleSheet.create({\n    container: { flex: 1, padding: ${3:16} },\n});\n"),
            snippet("typescript", "stack", "Expo Router stack",
                    "import { Stack } from 'expo-router';\n\nexport default function RootLayout() {\n    return <Stack screenOptions={{ headerShown: false }} />;\n}\n"),
        },
        {detect("package.json", {"\"react-native\"", "\"expo\""})}));

    out.push_back(manifest(
        "hela.ionic", "Ionic", "Mobile",
        "Ionic component and controller snippets; detects Ionic projects.", 20,
        {},
        {
            snippet("html", "page", "IonPage",
                    "<ion-page>\n    <ion-header>\n        <ion-toolbar>\n            <ion-title>${1:Title}</ion-title>\n        </ion-toolbar>\n    </ion-header>\n    <ion-content class=\"ion-padding\">\n        ${2}\n    </ion-content>\n</ion-page>\n"),
        },
        {detect("ionic.config.json"), detect("package.json", {"\"@ionic/core\"", "\"@ionic/react\"", "\"@ionic/angular\""})}));

    out.push_back(manifest(
        "hela.bootstrap", "Bootstrap", "Frontend",
        "Bootstrap grid, modal and form snippets; detects Bootstrap in package.json or HTML.", 20,
        {},
        {
            snippet("html", "grid", "Bootstrap grid",
                    "<div class=\"container\">\n    <div class=\"row g-${1:3}\">\n        <div class=\"col-md-${2:6}\">${3}</div>\n        <div class=\"col-md-${4:6}\">${5}</div>\n    </div>\n</div>\n"),
            snippet("html", "modal", "Bootstrap modal",
                    "<div class=\"modal fade\" id=\"${1:modal}\" tabindex=\"-1\">\n    <div class=\"modal-dialog\">\n        <div class=\"modal-content\">\n            <div class=\"modal-header\">\n                <h5 class=\"modal-title\">${2:Title}</h5>\n                <button type=\"button\" class=\"btn-close\" data-bs-dismiss=\"modal\"></button>\n            </div>\n            <div class=\"modal-body\">${3}</div>\n        </div>\n    </div>\n</div>\n"),
        },
        {detect("package.json", {"\"bootstrap\""}), detect("*.html", {"bootstrap"})}));
    out.push_back(manifest(
        "hela.node", "Node.js Runtime", "Backend",
        "Node.js built-in module snippets, runtime detection and npm/pnpm/yarn/bun tooling.", 20,
        {},
        {
            snippet("javascript", "server", "HTTP server",
                    "import http from 'node:http';\n\nconst server = http.createServer((req, res) => {\n    res.writeHead(200, { 'Content-Type': 'application/json' });\n    res.end(JSON.stringify({ ok: true }));\n});\n\nserver.listen(${1:3000}, () => console.log('http://localhost:${1:3000}'));\n"),
            snippet("javascript", "readfile", "read file",
                    "import { readFile } from 'node:fs/promises';\n\nconst data = await readFile(new URL('${1:./file.txt}', import.meta.url), 'utf8');\n"),
            snippet("javascript", "env", "environment variable",
                    "const ${1:name} = process.env.${2:VARIABLE} ?? '${3:default}';\n"),
            snippet("typescript", "graceful", "graceful shutdown",
                    "for (const signal of ['SIGINT', 'SIGTERM'] as const) {\n    process.on(signal, () => {\n        ${1:server.close()};\n        process.exit(0);\n    });\n}\n"),
        },
        {detect("package.json"), detect(".nvmrc")}));

    out.push_back(manifest(
        "hela.express", "Express", "Backend",
        "Express servers, routers, middleware and error handlers; detects Express projects.", 20,
        {},
        {
            snippet("javascript", "server", "Express server",
                    "import express from 'express';\n\nconst app = express();\napp.use(express.json());\n\napp.get('/${1:health}', (_req, res) => {\n    res.json({ status: 'ok' });\n});\n\napp.listen(${2:3000}, () => console.log('Listening on ${2:3000}'));\n"),
            snippet("typescript", "route", "Express route",
                    "router.${1:get}('/${2:path}', async (req, res, next) => {\n    try {\n        const result = await ${3:service.findAll()};\n        res.json(result);\n    } catch (error) {\n        next(error);\n    }\n});\n"),
            snippet("typescript", "middleware", "Express middleware",
                    "export function ${1:auth}(req: Request, res: Response, next: NextFunction) {\n    if (!req.headers.authorization) {\n        res.status(401).json({ error: 'Unauthorized' });\n        return;\n    }\n    next();\n}\n"),
            snippet("typescript", "error", "error handler",
                    "app.use((error: Error, _req: Request, res: Response, _next: NextFunction) => {\n    console.error(error);\n    res.status(500).json({ error: 'Internal server error' });\n});\n"),
        },
        {detect("package.json", {"\"express\""})}));
    out.push_back(manifest(
        "hela.nestjs", "NestJS", "Backend",
        "NestJS modules, controllers, services, guards and entity snippets.", 20,
        {},
        {
            snippet("typescript", "controller", "NestJS controller",
                    "import { Controller, Get } from '@nestjs/common';\n\n@Controller('${1:items}')\nexport class ${2:Items}Controller {\n    constructor(private readonly service: ${2:Items}Service) {}\n\n    @Get()\n    findAll() {\n        return this.service.findAll();\n    }\n}\n"),
            snippet("typescript", "service", "NestJS service",
                    "import { Injectable } from '@nestjs/common';\n\n@Injectable()\nexport class ${1:Items}Service {\n    ${2}\n}\n"),
            snippet("typescript", "module", "NestJS module",
                    "@Module({\n    controllers: [${1:ItemsController}],\n    providers: [${2:ItemsService}],\n    exports: [${2:ItemsService}],\n})\nexport class ${3:Items}Module {}\n"),
            snippet("typescript", "main", "NestJS bootstrap",
                    "import { NestFactory } from '@nestjs/core';\nimport { AppModule } from './app.module';\n\nasync function bootstrap() {\n    const app = await NestFactory.create(AppModule);\n    await app.listen(process.env.PORT ?? 3000);\n}\nvoid bootstrap();\n"),
        },
        {detect("nest-cli.json"), detect("package.json", {"\"@nestjs/core\""})}));

    out.push_back(manifest(
        "hela.fastify", "Fastify", "Backend",
        "Fastify servers, plugins, hooks and route schemas.", 20,
        {},
        {
            snippet("typescript", "server", "Fastify server",
                    "import Fastify from 'fastify';\n\nconst app = Fastify({ logger: true });\n\napp.get('/${1:health}', async () => ({ status: 'ok' }));\n\nawait app.listen({ port: ${2:3000}, host: '0.0.0.0' });\n"),
            snippet("typescript", "plugin", "Fastify plugin",
                    "import type { FastifyPluginAsync } from 'fastify';\n\nexport const ${1:name}Plugin: FastifyPluginAsync = async (app) => {\n    app.get('/${2:path}', async () => ${3:({})});\n};\n"),
            snippet("typescript", "route", "Fastify route with schema",
                    "app.${1:post}('/${2:items}', {\n    schema: {\n        body: { type: 'object', required: ['name'] },\n    },\n}, async (request, reply) => {\n    return { ok: true };\n});\n"),
        },
        {detect("package.json", {"\"fastify\""})}));

    out.push_back(manifest(
        "hela.koa", "Koa", "Backend",
        "Koa apps, middleware and router snippets.", 20,
        {},
        {
            snippet("typescript", "app", "Koa app",
                    "import Koa from 'koa';\nimport Router from '@koa/router';\n\nconst app = new Koa();\nconst router = new Router();\n\nrouter.get('/${1:health}', (ctx) => {\n    ctx.body = { status: 'ok' };\n});\n\napp.use(router.routes()).use(router.allowedMethods());\napp.listen(${2:3000});\n"),
            snippet("typescript", "middleware", "Koa middleware",
                    "app.use(async (ctx, next) => {\n    const started = Date.now();\n    await next();\n    console.log(ctx.method, ctx.url, Date.now() - started);\n});\n"),
        },
        {detect("package.json", {"\"koa\""})}));

    out.push_back(manifest(
        "hela.hono", "Hono", "Backend",
        "Hono edge apps, routes, middleware and validation snippets.", 20,
        {},
        {
            snippet("typescript", "app", "Hono app",
                    "import { Hono } from 'hono';\n\nconst app = new Hono();\n\napp.get('/${1:health}', (c) => c.json({ status: 'ok' }));\n\nexport default app;\n"),
            snippet("typescript", "route", "Hono route with validator",
                    "app.${1:post}('/${2:items}', zValidator('json', ${3:itemSchema}), (c) => {\n    const input = c.req.valid('json');\n    return c.json(input, 201);\n});\n"),
        },
        {detect("package.json", {"\"hono\""})}));
    out.push_back(manifest(
        "hela.django", "Django", "Backend",
        "Django models, views, URLs, forms and tests with manage.py/requirements detection.", 20,
        {},
        {
            snippet("python", "model", "Django model",
                    "from django.db import models\n\n\nclass ${1:Item}(models.Model):\n    ${2:name} = models.CharField(max_length=200)\n    created_at = models.DateTimeField(auto_now_add=True)\n\n    def __str__(self) -> str:\n        return self.${2:name}\n"),
            snippet("python", "view", "Django view",
                    "from django.shortcuts import render\n\n\ndef ${1:index}(request):\n    ${2:context = {}}\n    return render(request, \"${3:index}.html\", {\"context\": context})\n"),
            snippet("python", "urls", "urlpatterns",
                    "from django.urls import path\nfrom . import views\n\nurlpatterns = [\n    path(\"${1:}\", views.${2:index}, name=\"${3:index}\"),\n]\n"),
            snippet("python", "form", "Django form",
                    "from django import forms\n\n\nclass ${1:ItemForm}(forms.ModelForm):\n    class Meta:\n        model = ${2:Item}\n        fields = [\"${3:name}\"]\n"),
            snippet("python", "test", "Django test",
                    "from django.test import TestCase\n\n\nclass ${1:ItemTests}(TestCase):\n    def test_${2:creates_item}(self) -> None:\n        self.assertTrue(True)\n"),
        },
        {detect("manage.py", {"django"}), detect("requirements.txt", {"django"}),
         detect("pyproject.toml", {"django"})}));

    out.push_back(manifest(
        "hela.flask", "Flask", "Backend",
        "Flask apps, routes, blueprints, error handlers and tests with Flask project detection.", 20,
        {},
        {
            snippet("python", "app", "Flask app",
                    "from flask import Flask, jsonify\n\napp = Flask(__name__)\n\n\n@app.get(\"/${1:health}\")\ndef ${2:health}():\n    return jsonify(status=\"ok\")\n\n\nif __name__ == \"__main__\":\n    app.run(debug=True)\n"),
            snippet("python", "route", "Flask route",
                    "@app.${1:get}(\"/${2:items}\")\ndef ${3:list_items}():\n    ${4:return jsonify([])}\n"),
            snippet("python", "blueprint", "Flask blueprint",
                    "from flask import Blueprint\n\nbp = Blueprint(\"${1:items}\", __name__, url_prefix=\"/${1:items}\")\n\n\n@bp.get(\"\")\ndef list_${1:items}():\n    return \"\"\n"),
            snippet("python", "error", "Flask error handler",
                    "@app.errorhandler(${1:404})\ndef handle_error(error):\n    return jsonify(error=str(error)), ${1:404}\n"),
        },
        {detect("requirements.txt", {"flask"}), detect("pyproject.toml", {"flask"}),
         detect("Pipfile", {"flask"}), detect("app.py", {"flask"})}));
    out.push_back(manifest(
        "hela.fastapi", "FastAPI", "Backend",
        "FastAPI apps, Pydantic models, dependencies, routers and tests with project detection.", 20,
        {},
        {
            snippet("python", "app", "FastAPI app",
                    "from fastapi import FastAPI\n\napp = FastAPI(title=\"${1:Service}\")\n\n\n@app.get(\"/${2:health}\")\nasync def ${3:health}() -> dict[str, str]:\n    return {\"status\": \"ok\"}\n"),
            snippet("python", "route", "FastAPI route",
                    "@app.${1:post}(\"/${2:items}\", response_model=${3:Item})\nasync def ${4:create_item}(payload: ${3:Item}) -> ${3:Item}:\n    ${5:return payload}\n"),
            snippet("python", "model", "Pydantic model",
                    "from pydantic import BaseModel, Field\n\n\nclass ${1:Item}(BaseModel):\n    id: int = Field(default=${2:0})\n    name: str\n"),
            snippet("python", "router", "FastAPI router",
                    "from fastapi import APIRouter\n\nrouter = APIRouter(prefix=\"/${1:items}\", tags=[\"${1:items}\"])\n\n\n@router.get(\"\")\nasync def list_${1:items}() -> list[dict[str, str]]:\n    return []\n"),
            snippet("python", "test", "FastAPI test",
                    "from fastapi.testclient import TestClient\nfrom app.main import app\n\nclient = TestClient(app)\n\n\ndef test_${1:health}() -> None:\n    response = client.get(\"/${2:health}\")\n    assert response.status_code == 200\n"),
        },
        {detect("requirements.txt", {"fastapi"}), detect("pyproject.toml", {"fastapi"}),
         detect("Pipfile", {"fastapi"})}));

    out.push_back(manifest(
        "hela.celery", "Celery", "Backend",
        "Celery tasks, beat schedules and worker snippets with project detection.", 20,
        {},
        {
            snippet("python", "task", "Celery task",
                    "from celery import shared_task\n\n\n@shared_task(bind=True, max_retries=3)\ndef ${1:run}(self, ${2:payload}):\n    ${3:return payload}\n"),
            snippet("python", "app", "Celery app",
                    "from celery import Celery\n\ncelery_app = Celery(\"${1:worker}\", broker=\"${2:redis://localhost:6379/0}\")\n"),
        },
        {detect("requirements.txt", {"celery"}), detect("pyproject.toml", {"celery"}),
         detect("celery.py")}));

    out.push_back(manifest(
        "hela.sqlalchemy", "SQLAlchemy", "Data",
        "SQLAlchemy ORM models, sessions and queries with project detection.", 20,
        {},
        {
            snippet("python", "model", "SQLAlchemy model",
                    "from sqlalchemy import String\nfrom sqlalchemy.orm import DeclarativeBase, Mapped, mapped_column\n\n\nclass Base(DeclarativeBase):\n    pass\n\n\nclass ${1:Item}(Base):\n    __tablename__ = \"${2:items}\"\n\n    id: Mapped[int] = mapped_column(primary_key=True)\n    name: Mapped[str] = mapped_column(String(200))\n"),
            snippet("python", "session", "SQLAlchemy session",
                    "from sqlalchemy.orm import Session\n\nwith Session(engine) as session:\n    ${1:items} = session.scalars(select(${2:Item})).all()\n"),
        },
        {detect("requirements.txt", {"sqlalchemy"}), detect("pyproject.toml", {"sqlalchemy"}),
         detect("Pipfile", {"sqlalchemy"})}));

    out.push_back(manifest(
        "hela.pytest", "pytest", "Python",
        "pytest configuration, fixtures and parametrized test snippets.", 20,
        {},
        {
            snippet("python", "fixture", "pytest fixture",
                    "import pytest\n\n\n@pytest.fixture()\ndef ${1:client}():\n    ${2:yield object()}\n"),
            snippet("python", "test", "pytest test",
                    "def test_${1:name}(${2}) -> None:\n    assert ${3:True}\n"),
            snippet("python", "parametrize", "parametrized test",
                    "@pytest.mark.parametrize(\"${1:value}\", [${2:1, 2, 3}])\ndef test_${3:names}(${1:value}) -> None:\n    assert ${1:value} > 0\n"),
        },
        {detect("pytest.ini"), detect("pyproject.toml", {"pytest"}),
         detect("requirements.txt", {"pytest"}), detect("Pipfile", {"pytest"}),
         detect("conftest.py")}));
    out.push_back(manifest(
        "hela.gin", "Gin", "Backend",
        "Gin web framework handlers, middleware and router groups with go.mod detection.", 20,
        {},
        {
            snippet("go", "main", "Gin server",
                    "package main\n\nimport \"github.com/gin-gonic/gin\"\n\nfunc main() {\n    r := gin.Default()\n    r.GET(\"/${1:health}\", func(c *gin.Context) {\n        c.JSON(200, gin.H{\"status\": \"ok\"})\n    })\n    r.Run(\":${2:8080}\")\n}\n"),
            snippet("go", "handler", "Gin handler",
                    "func ${1:listItems}(c *gin.Context) {\n    ${2:items, err := service.List(c.Request.Context())}\n    if err != nil {\n        c.JSON(500, gin.H{\"error\": err.Error()})\n        return\n    }\n    c.JSON(200, items)\n}\n"),
            snippet("go", "middleware", "Gin middleware",
                    "func ${1:auth}() gin.HandlerFunc {\n    return func(c *gin.Context) {\n        if ${2:c.GetHeader(\"Authorization\") == \"\"} {\n            c.AbortWithStatusJSON(401, gin.H{\"error\": \"unauthorized\"})\n            return\n        }\n        c.Next()\n    }\n}\n"),
        },
        {detect("go.mod", {"gin-gonic/gin"})}));

    out.push_back(manifest(
        "hela.echo", "Echo", "Backend",
        "Echo web framework handlers, middleware and route snippets.", 20,
        {},
        {
            snippet("go", "main", "Echo server",
                    "package main\n\nimport (\n    \"net/http\"\n\n    \"github.com/labstack/echo/v4\"\n)\n\nfunc main() {\n    e := echo.New()\n    e.GET(\"/${1:health}\", func(c echo.Context) error {\n        return c.JSON(http.StatusOK, map[string]string{\"status\": \"ok\"})\n    })\n    e.Logger.Fatal(e.Start(\":${2:8080}\"))\n}\n"),
            snippet("go", "handler", "Echo handler",
                    "func ${1:listItems}(c echo.Context) error {\n    ${2:items := []string{}}\n    return c.JSON(http.StatusOK, items)\n}\n"),
        },
        {detect("go.mod", {"labstack/echo"})}));

    out.push_back(manifest(
        "hela.fiber", "Fiber", "Backend",
        "Fiber handlers, middleware and app snippets with go.mod detection.", 20,
        {},
        {
            snippet("go", "main", "Fiber app",
                    "package main\n\nimport \"github.com/gofiber/fiber/v2\"\n\nfunc main() {\n    app := fiber.New()\n    app.Get(\"/${1:health}\", func(c *fiber.Ctx) error {\n        return c.JSON(fiber.Map{\"status\": \"ok\"})\n    })\n    app.Listen(\":${2:3000}\")\n}\n"),
            snippet("go", "handler", "Fiber handler",
                    "func ${1:handler}(c *fiber.Ctx) error {\n    ${2:return c.SendStatus(fiber.StatusNoContent)}\n}\n"),
        },
        {detect("go.mod", {"gofiber/fiber"})}));

    out.push_back(manifest(
        "hela.chi", "Chi", "Backend",
        "Chi router, middleware and handler snippets with go.mod detection.", 20,
        {},
        {
            snippet("go", "router", "Chi router",
                    "r := chi.NewRouter()\n\nr.Use(middleware.Logger)\nr.Get(\"/${1:health}\", func(w http.ResponseWriter, r *http.Request) {\n    w.WriteHeader(http.StatusOK)\n})\n"),
        },
        {detect("go.mod", {"go-chi/chi"})}));

    out.push_back(manifest(
        "hela.grpc", "gRPC", "Backend",
        "gRPC server/client snippets for Go and Rust with proto/grpc project detection.", 20,
        {},
        {
            snippet("go", "server", "gRPC server",
                    "lis, err := net.Listen(\"tcp\", \":${1:50051})\nif err != nil {\n    log.Fatalf(\"listen: %v\", err)\n}\nserver := grpc.NewServer()\n${2:pb.RegisterItemServiceServer(server, &service{})}\nlog.Fatal(server.Serve(lis))\n"),
            snippet("rust", "tonic", "Tonic service",
                    "#[tonic::async_trait]\nimpl ${1:item_service_server::ItemService} for ${2:MyItemService} {\n    async fn ${3:get_item}(\n        &self,\n        request: Request<GetItemRequest>,\n    ) -> Result<Response<Item>, Status> {\n        ${4:Err(Status::unimplemented(\"not implemented\"))}\n    }\n}\n"),
        },
        {detect("*.proto"), detect("go.mod", {"google.golang.org/grpc"})}));
    out.push_back(manifest(
        "hela.axum", "Axum", "Backend",
        "Axum routers, handlers, state, middleware and tests with Cargo.toml detection.", 20,
        {},
        {
            snippet("rust", "main", "Axum server",
                    "use axum::{routing::get, Router};\n\n#[tokio::main]\nasync fn main() {\n    let app = Router::new().route(\"/${1:health}\", get(${2:health}));\n    let listener = tokio::net::TcpListener::bind(\"0.0.0.0:${3:3000}\").await.unwrap();\n    axum::serve(listener, app).await.unwrap();\n}\n\nasync fn ${2:health}() -> &'static str {\n    \"ok\"\n}\n"),
            snippet("rust", "handler", "Axum handler",
                    "async fn ${1:list_items}(State(state): State<${2:AppState}>) -> Result<Json<Vec<${3:Item}>>, StatusCode> {\n    ${4:Ok(Json(Vec::new()))}\n}\n"),
            snippet("rust", "router", "Axum router",
                    "Router::new()\n    .route(\"/${1:items}\", get(${2:list_items}).post(${3:create_item}))\n    .with_state(${4:state})\n"),
            snippet("rust", "middleware", "Axum middleware",
                    "async fn ${1:auth}(request: Request, next: Next) -> Response {\n    ${2}\n    next.run(request).await\n}\n"),
        },
        {detect("Cargo.toml", {"axum"})}));

    out.push_back(manifest(
        "hela.actix", "Actix Web", "Backend",
        "Actix Web handlers, app configuration and tests with Cargo.toml detection.", 20,
        {},
        {
            snippet("rust", "main", "Actix Web server",
                    "use actix_web::{web, App, HttpServer, Responder};\n\n#[actix_web::main]\nasync fn main() -> std::io::Result<()> {\n    HttpServer::new(|| App::new().route(\"/${1:health}\", web::get().to(${2:health})))\n        .bind((\"0.0.0.0\", ${3:8080}))?\n        .run()\n        .await\n}\n\nasync fn ${2:health}() -> impl Responder {\n    \"ok\"\n}\n"),
            snippet("rust", "handler", "Actix handler",
                    "async fn ${1:handler}(path: web::Path<${2:u32}>) -> impl Responder {\n    format!(\"id: {}\", path.into_inner())\n}\n"),
        },
        {detect("Cargo.toml", {"actix-web"})}));

    out.push_back(manifest(
        "hela.rocket", "Rocket", "Backend",
        "Rocket routes, guards and launch snippets with Cargo.toml detection.", 20,
        {},
        {
            snippet("rust", "route", "Rocket route",
                    "#[get(\"/${1:health}\")]\nfn ${2:health}() -> &'static str {\n    \"ok\"\n}\n\n#[launch]\nfn rocket() -> _ {\n    rocket::build().mount(\"/\", routes![${2:health}])\n}\n"),
        },
        {detect("Cargo.toml", {"rocket"})}));

    out.push_back(manifest(
        "hela.tauri", "Tauri", "Backend",
        "Tauri commands, setup hooks and frontend invoke snippets; detects tauri.conf.json and Cargo.toml.", 20,
        {},
        {
            snippet("rust", "command", "Tauri command",
                    "#[tauri::command]\nfn ${1:greet}(name: &str) -> String {\n    format!(\"Hello, {name}!\")\n}\n"),
            snippet("rust", "setup", "Tauri builder",
                    "fn main() {\n    tauri::Builder::default()\n        .invoke_handler(tauri::generate_handler![${1:greet}])\n        .run(tauri::generate_context!())\n        .expect(\"error while running tauri application\");\n}\n"),
            snippet("typescript", "invoke", "Tauri invoke",
                    "const result = await window.__TAURI_INTERNALS__.invoke<${1:string}>('${2:greet}', { ${3:name} });\n"),
        },
        {detect("tauri.conf.json"), detect("Cargo.toml", {"tauri"})}));

    out.push_back(manifest(
        "hela.tokio", "Tokio", "Backend",
        "Tokio runtime, task spawning and select snippets with Cargo.toml detection.", 20,
        {},
        {
            snippet("rust", "main", "Tokio main",
                    "#[tokio::main]\nasync fn main() -> Result<(), Box<dyn std::error::Error>> {\n    ${1}\n    Ok(())\n}\n"),
            snippet("rust", "spawn", "tokio::spawn",
                    "let handle = tokio::spawn(async move {\n    ${1}\n});\nhandle.await?;\n"),
            snippet("rust", "select", "tokio::select!",
                    "tokio::select! {\n    ${1:value = rx.recv()} => ${2:println!(\"{value:?}\")},\n    _ = tokio::time::sleep(std::time::Duration::from_secs(${3:1})) => ${4:break},\n}\n"),
        },
        {detect("Cargo.toml", {"tokio"})}));
    out.push_back(manifest(
        "hela.dotnet", ".NET SDK", "Backend",
        ".NET project files, top-level programs, records and project configuration snippets; detects csproj/fsproj/vbproj/sln projects.", 20,
        {},
        {
            snippet("csharp", "program", "top-level Program.cs",
                    "var builder = WebApplication.CreateBuilder(args);\n${1}\nvar app = builder.Build();\n${2}\napp.Run();\n"),
            snippet("csharp", "record", "record", "public sealed record ${1:Item}(string ${2:Name}, int ${3:Value});\n"),
            snippet("csharp", "class", "class", "public sealed class ${1:Service}\n{\n    ${2}\n}\n"),
            snippet("xml", "csproj", "SDK-style csproj",
                    "<Project Sdk=\"Microsoft.NET.Sdk\">\n  <PropertyGroup>\n    <OutputType>${1:Exe}</OutputType>\n    <TargetFramework>net${2:8.0}</TargetFramework>\n    <ImplicitUsings>enable</ImplicitUsings>\n    <Nullable>enable</Nullable>\n  </PropertyGroup>\n</Project>\n"),
            snippet("fsharp", "program", "F# program", "[<EntryPoint>]\nlet main argv =\n    ${1:printfn \"Hello, Helheim\"}\n    0\n"),
        },
        {detect("*.csproj"), detect("*.fsproj"), detect("*.vbproj"), detect("*.sln")}));

    out.push_back(manifest(
        "hela.aspnet", "ASP.NET Core", "Backend",
        "ASP.NET controllers, minimal APIs, middleware, EF Core and SignalR snippets; detects .NET web projects.", 20,
        {},
        {
            snippet("csharp", "program", "minimal API Program.cs",
                    "var builder = WebApplication.CreateBuilder(args);\nbuilder.Services.AddOpenApi();\n\nvar app = builder.Build();\n\napp.MapGet(\"/${1:health}\", () => Results.Ok(new { status = \"ok\" }));\n\napp.Run();\n"),
            snippet("csharp", "controller", "API controller",
                    "[ApiController]\n[Route(\"api/[controller]\")]\npublic class ${1:Items}Controller(${2:IItemsService} service) : ControllerBase\n{\n    [HttpGet]\n    public async Task<ActionResult<IEnumerable<${3:Item}>>> GetAll(CancellationToken cancellationToken)\n    {\n        return Ok(await service.GetAllAsync(cancellationToken));\n    }\n}\n"),
            snippet("csharp", "endpoint", "minimal API endpoint",
                    "app.Map${1:Get}(\"/api/${2:items}\", async (${3:IItemsService} service) =>\n{\n    return Results.Ok(await service.GetAllAsync());\n});\n"),
            snippet("csharp", "middleware", "custom middleware",
                    "public sealed class ${1:RequestLoggingMiddleware}(RequestDelegate next)\n{\n    public async Task InvokeAsync(HttpContext context, ILogger<${1:RequestLoggingMiddleware}> logger)\n    {\n        logger.LogInformation(\"{Method} {Path}\", context.Request.Method, context.Request.Path);\n        await next(context);\n    }\n}\n"),
            snippet("csharp", "dbcontext", "EF Core DbContext",
                    "public sealed class ${1:AppDbContext}(DbContextOptions<${1:AppDbContext}> options) : DbContext(options)\n{\n    public DbSet<${2:Item}> ${3:Items} => Set<${2:Item}>();\n}\n"),
        },
        {detect("*.csproj", {"microsoft.net.sdk.web", "microsoft.aspnetcore"}),
         detect("Program.cs", {"webapplication"})}));

    out.push_back(manifest(
        "hela.blazor", "Blazor", "Frontend",
        "Blazor components, pages, DI injection and event snippets; detects Razor and Blazor projects.", 20,
        {},
        {
            snippet("razor", "component", "Blazor component",
                    "<div class=\"${1:panel}\">\n    <h3>${2:Title}</h3>\n    ${3:@ChildContent}\n</div>\n\n@code {\n    [Parameter] public string ${2:Title} { get; set; } = \"\";\n    [Parameter] public RenderFragment? ${3:ChildContent} { get; set; }\n}\n"),
            snippet("razor", "page", "Blazor page",
                    "@page \"/${1:items}\"\n@inject ${2:IItemsService} Items\n\n<PageTitle>${3:Items}</PageTitle>\n\n${4}\n\n@code {\n    ${5}\n}\n"),
            snippet("razor", "inject", "DI injection", "@inject ${1:NavigationManager} Navigation\n"),
            snippet("csharp", "event", "Blazor event handler",
                    "private async Task ${1:HandleClick}()\n{\n    ${2:await Task.CompletedTask;}\n}\n"),
        },
        {detect("*.razor"), detect("*.csproj", {"microsoft.net.sdk.blazorwebassembly"})}));

    out.push_back(manifest(
        "hela.maui", ".NET MAUI", "Mobile",
        "MAUI pages, view models and builder snippets; detects MAUI projects.", 20,
        {},
        {
            snippet("csharp", "program", "MAUI Program.cs",
                    "public static MauiApp CreateMauiApp()\n{\n    var builder = MauiApp.CreateBuilder();\n    builder\n        .UseMauiApp<App>()\n        .ConfigureFonts(fonts =>\n        {\n            fonts.AddFont(\"OpenSans-Regular.ttf\", \"OpenSansRegular\");\n        });\n    return builder.Build();\n}\n"),
            snippet("csharp", "page", "ContentPage",
                    "public sealed class ${1:MainPage} : ContentPage\n{\n    public ${1:MainPage}()\n    {\n        Content = new VerticalStackLayout\n        {\n            Children = { new Label { Text = \"${2:Hello, Helheim}\" } },\n        };\n    }\n}\n"),
        },
        {detect("*.csproj", {"usemaui"})}));

    out.push_back(manifest(
        "hela.unity", "Unity Engine", "Game",
        "Unity MonoBehaviour, ScriptableObject and coroutine snippets; detects Unity projects.", 20,
        {},
        {
            snippet("csharp", "monobehaviour", "MonoBehaviour",
                    "using UnityEngine;\n\npublic sealed class ${1:Controller} : MonoBehaviour\n{\n    [SerializeField] private float ${2:speed} = 5f;\n\n    private void Update()\n    {\n        ${3}\n    }\n}\n"),
            snippet("csharp", "scriptable", "ScriptableObject",
                    "using UnityEngine;\n\n[CreateAssetMenu(fileName = \"${1:Item}\", menuName = \"${2:Data}/${1:Item}\")]\npublic sealed class ${1:Item}Data : ScriptableObject\n{\n    public ${3:string} label;\n}\n"),
            snippet("csharp", "coroutine", "Coroutine",
                    "private IEnumerator ${1:WaitRoutine}()\n{\n    yield return new WaitForSeconds(${2:1f});\n    ${3}\n}\n"),
        },
        {detect("ProjectSettings/ProjectVersion.txt", {"m_editorversion"}),
         detect("*.csproj", {"unityengine"})}));
    out.push_back(manifest(
        "hela.spring", "Spring Boot", "Backend",
        "Spring Boot controllers, services, repositories, configuration and tests; detects Maven/Gradle projects.", 20,
        {},
        {
            snippet("java", "application", "Spring application",
                    "@SpringBootApplication\npublic class ${1:Application} {\n    public static void main(String[] args) {\n        SpringApplication.run(${1:Application}.class, args);\n    }\n}\n"),
            snippet("java", "controller", "Spring REST controller",
                    "@RestController\n@RequestMapping(\"/api/${1:items}\")\npublic class ${2:Item}Controller {\n    private final ${2:Item}Service service;\n\n    public ${2:Item}Controller(${2:Item}Service service) {\n        this.service = service;\n    }\n\n    @GetMapping\n    public List<${2:Item}> list() {\n        return service.findAll();\n    }\n}\n"),
            snippet("java", "service", "Spring service",
                    "@Service\npublic class ${1:Item}Service {\n    ${2}\n}\n"),
            snippet("java", "entity", "JPA entity",
                    "@Entity\n@Table(name = \"${1:items}\")\npublic class ${2:Item} {\n    @Id\n    @GeneratedValue(strategy = GenerationType.IDENTITY)\n    private Long id;\n\n    private String name;\n}\n"),
            snippet("java", "repository", "Spring repository",
                    "public interface ${1:Item}Repository extends JpaRepository<${2:Item}, Long> {\n}\n"),
            snippet("kotlin", "controller", "Kotlin Spring controller",
                    "@RestController\n@RequestMapping(\"/api/${1:items}\")\nclass ${2:Item}Controller(private val service: ${2:Item}Service) {\n    @GetMapping\n    fun list(): List<${2:Item}> = service.findAll()\n}\n"),
        },
        {detect("pom.xml", {"spring-boot"}), detect("build.gradle", {"spring-boot"}),
         detect("build.gradle.kts", {"spring-boot"})}));

    out.push_back(manifest(
        "hela.quarkus", "Quarkus", "Backend",
        "Quarkus resources, CDI beans and configuration snippets.", 20,
        {},
        {
            snippet("java", "resource", "Quarkus resource",
                    "@Path(\"/api/${1:items}\")\npublic class ${2:Item}Resource {\n    @GET\n    @Produces(MediaType.APPLICATION_JSON)\n    public List<${2:Item}> list() {\n        return ${3:List.of()};\n    }\n}\n"),
            snippet("java", "bean", "CDI bean",
                    "@ApplicationScoped\npublic class ${1:Item}Service {\n    ${2}\n}\n"),
        },
        {detect("pom.xml", {"quarkus"}), detect("build.gradle", {"quarkus"}),
         detect("build.gradle.kts", {"quarkus"})}));

    out.push_back(manifest(
        "hela.micronaut", "Micronaut", "Backend",
        "Micronaut controllers, factories, clients and scheduled job snippets.", 20,
        {},
        {
            snippet("java", "controller", "Micronaut controller",
                    "@Controller(\"/api/${1:items}\")\npublic class ${2:Item}Controller {\n    private final ${2:Item}Service service;\n\n    public ${2:Item}Controller(${2:Item}Service service) {\n        this.service = service;\n    }\n\n    @Get\n    public List<${2:Item}> list() {\n        return service.findAll();\n    }\n}\n"),
            snippet("java", "client", "Micronaut HTTP client",
                    "@Client(\"/api/${1:items}\")\npublic interface ${2:Item}Client {\n    @Get\n    List<${3:Item}> list();\n}\n"),
        },
        {detect("pom.xml", {"micronaut"}), detect("build.gradle", {"micronaut"}),
         detect("build.gradle.kts", {"micronaut"})}));
    out.push_back(manifest(
        "hela.android", "Android", "Mobile",
        "Android activities, fragments, ViewModels, Compose and manifest snippets; detects Gradle Android projects.", 20,
        {},
        {
            snippet("kotlin", "activity", "Android activity",
                    "class ${1:MainActivity} : ComponentActivity() {\n    override fun onCreate(savedInstanceState: Bundle?) {\n        super.onCreate(savedInstanceState)\n        setContentView(R.layout.activity_${2:main})\n    }\n}\n"),
            snippet("kotlin", "composable", "Jetpack Compose screen",
                    "@Composable\nfun ${1:Screen}(viewModel: ${2:ScreenViewModel} = viewModel()) {\n    Scaffold { padding ->\n        Text(\"${3:Hello, Helheim}\", Modifier.padding(padding))\n    }\n}\n"),
            snippet("kotlin", "viewmodel", "Android ViewModel",
                    "class ${1:ScreenViewModel} : ViewModel() {\n    private val _state = MutableStateFlow(${2:UiState()})\n    val state: StateFlow<${2:UiState}> = _state.asStateFlow()\n}\n"),
            snippet("kotlin", "fragment", "Android fragment",
                    "class ${1:ListFragment} : Fragment() {\n    private val viewModel: ${2:ListViewModel} by viewModels()\n\n    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {\n        super.onViewCreated(view, savedInstanceState)\n        ${3}\n    }\n}\n"),
            snippet("xml", "manifest", "AndroidManifest.xml",
                    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">\n    <application android:label=\"${1:App}\" android:theme=\"@style/Theme.${1:App}\">\n        <activity android:name=\".${2:MainActivity}\" android:exported=\"true\">\n            <intent-filter>\n                <action android:name=\"android.intent.action.MAIN\" />\n                <category android:name=\"android.intent.category.LAUNCHER\" />\n            </intent-filter>\n        </activity>\n    </application>\n</manifest>\n"),
        },
        {detect("AndroidManifest.xml"), detect("*.gradle", {"com.android.application"}),
         detect("*.gradle.kts", {"com.android.application"})}));

    out.push_back(manifest(
        "hela.ktor", "Ktor", "Backend",
        "Ktor applications, routing, plugins and HTTP client snippets.", 20,
        {},
        {
            snippet("kotlin", "application", "Ktor application",
                    "fun main() {\n    embeddedServer(Netty, port = ${1:8080}, host = \"0.0.0.0\") {\n        module()\n    }.start(wait = true)\n}\n\nfun Application.module() {\n    routing {\n        get(\"/${2:health}\") {\n            call.respondText(\"ok\")\n        }\n    }\n}\n"),
            snippet("kotlin", "route", "Ktor route",
                    "route(\"/${1:items}\") {\n    get {\n        call.respond(${2:service.findAll()})\n    }\n    post {\n        val item = call.receive<${3:Item}>()\n        call.respond(HttpStatusCode.Created, item)\n    }\n}\n"),
            snippet("kotlin", "client", "Ktor client",
                    "val client = HttpClient(CIO) { install(ContentNegotiation) { json() } }\nval items: List<${1:Item}> = client.get(\"${baseUrl}/${2:items}\").body()\n"),
        },
        {detect("build.gradle.kts", {"ktor"}), detect("pom.xml", {"ktor"}),
         detect("build.gradle", {"ktor"})}));

    out.push_back(manifest(
        "hela.flutter", "Flutter", "Mobile",
        "Flutter apps, widgets, state management and widget tests; detects pubspec.yaml with Flutter.", 20,
        {},
        {
            snippet("dart", "app", "Flutter app",
                    "import 'package:flutter/material.dart';\n\nvoid main() => runApp(const ${1:MyApp}());\n\nclass ${1:MyApp} extends StatelessWidget {\n  const ${1:MyApp}({super.key});\n\n  @override\n  Widget build(BuildContext context) {\n    return MaterialApp(\n      theme: ThemeData.dark(),\n      home: const ${2:HomePage}(),\n    );\n  }\n}\n"),
            snippet("dart", "scaffold", "Scaffold screen",
                    "class ${1:HomePage} extends StatelessWidget {\n  const ${1:HomePage}({super.key});\n\n  @override\n  Widget build(BuildContext context) {\n    return Scaffold(\n      appBar: AppBar(title: const Text('${2:Title}')),\n      body: const Center(child: Text('${3:Hello, Helheim}')),\n    );\n  }\n}\n"),
            snippet("dart", "provider", "Riverpod provider",
                    "final ${1:counterProvider} = StateNotifierProvider<${2:Counter}, int>((ref) => ${2:Counter}());\n"),
            snippet("dart", "test", "Flutter widget test",
                    "testWidgets('${1:renders home}', (tester) async {\n  await tester.pumpWidget(const ${2:MyApp}());\n  expect(find.text('${3:Hello}'), findsOneWidget);\n});\n"),
        },
        {detect("pubspec.yaml", {"flutter"})}));
    out.push_back(manifest(
        "hela.swiftui", "SwiftUI", "Frontend",
        "SwiftUI views, state, lists and previews; detects SwiftUI imports and Xcode projects.", 20,
        {},
        {
            snippet("swift", "view", "SwiftUI view",
                    "struct ${1:ContentView}: View {\n    @State private var ${2:count} = 0\n\n    var body: some View {\n        VStack {\n            Text(\"Count: ${2:count}\")\n            Button(\"Increment\") { ${2:count} += 1 }\n        }\n        .padding()\n    }\n}\n"),
            snippet("swift", "app", "SwiftUI app",
                    "@main\nstruct ${1:MyApp}: App {\n    var body: some Scene {\n        WindowGroup {\n            ${2:ContentView}()\n        }\n    }\n}\n"),
            snippet("swift", "list", "SwiftUI list",
                    "List(${1:items}, id: \\.id) { item in\n    Text(item.${2:name})\n}\n"),
            snippet("swift", "preview", "SwiftUI preview", "#Preview {\n    ${1:ContentView}()\n}\n"),
        },
        {detect("*.swift", {"import swiftui"}), detect("Package.swift", {"swiftui"})}));

    out.push_back(manifest(
        "hela.rails", "Ruby on Rails", "Backend",
        "Rails models, controllers, migrations, routes, jobs and tests; detects Gemfile/rails projects.", 20,
        {},
        {
            snippet("ruby", "model", "Rails model",
                    "class ${1:Item} < ApplicationRecord\n  validates :${2:name}, presence: true\nend\n"),
            snippet("ruby", "controller", "Rails controller",
                    "class ${1:Items}Controller < ApplicationController\n  def index\n    @${2:items} = ${1:Item}.all\n  end\n\n  def create\n    ${1:Item}.create!(${3:item_params})\n    redirect_to ${2:items}_path\n  end\nend\n"),
            snippet("ruby", "migration", "Rails migration",
                    "class Create${1:Items} < ActiveRecord::Migration[7.1]\n  def change\n    create_table :${2:items} do |t|\n      t.string :${3:name}, null: false\n      t.timestamps\n    end\n  end\nend\n"),
            snippet("ruby", "routes", "Rails routes",
                    "Rails.application.routes.draw do\n  resources :${1:items}\n  root \"${2:home}#index\"\nend\n"),
            snippet("ruby", "job", "ActiveJob",
                    "class ${1:ProcessJob} < ApplicationJob\n  queue_as :default\n\n  def perform(${2:record})\n    ${3}\n  end\nend\n"),
        },
        {detect("Gemfile", {"rails"}), detect("bin/rails"), detect("config/application.rb")}));

    out.push_back(manifest(
        "hela.laravel", "Laravel", "Backend",
        "Laravel controllers, models, migrations, routes and Blade snippets; detects Laravel projects.", 20,
        {},
        {
            snippet("php", "controller", "Laravel controller",
                    "<?php\n\nnamespace App\\Http\\Controllers;\n\nuse App\\Models\\${1:Item};\nuse Illuminate\\Http\\Request;\n\nclass ${2:Item}Controller extends Controller\n{\n    public function index()\n    {\n        return ${1:Item}::query()->latest()->get();\n    }\n}\n"),
            snippet("php", "model", "Eloquent model",
                    "<?php\n\nnamespace App\\Models;\n\nuse Illuminate\\Database\\Eloquent\\Model;\n\nclass ${1:Item} extends Model\n{\n    protected $fillable = ['${2:name}'];\n}\n"),
            snippet("php", "migration", "Laravel migration",
                    "return new class extends Migration {\n    public function up(): void\n    {\n        Schema::create('${1:items}', function (Blueprint $table) {\n            $table->id();\n            $table->string('${2:name}');\n            $table->timestamps();\n        });\n    }\n\n    public function down(): void\n    {\n        Schema::dropIfExists('${1:items}');\n    }\n};\n"),
            snippet("php", "routes", "Laravel routes",
                    "use App\\Http\\Controllers\\${1:Item}Controller;\nuse Illuminate\\Support\\Facades\\Route;\n\nRoute::apiResource('${2:items}', ${1:Item}Controller::class);\n"),
            snippet("html", "blade", "Blade layout",
                    "<!DOCTYPE html>\n<html lang=\"{{ str_replace('_', '-', app()->getLocale()) }}\">\n<head>\n    <meta charset=\"utf-8\">\n    <title>@yield('title', '${1:App}')</title>\n</head>\n<body>\n    @yield('content')\n</body>\n</html>\n"),
        },
        {detect("composer.json", {"laravel/framework"}), detect("artisan")}));
    out.push_back(manifest(
        "hela.symfony", "Symfony", "Backend",
        "Symfony controllers, entities, repositories and console command snippets.", 20,
        {},
        {
            snippet("php", "controller", "Symfony controller",
                    "<?php\n\nnamespace App\\Controller;\n\nuse Symfony\\Bundle\\FrameworkBundle\\Controller\\AbstractController;\nuse Symfony\\Component\\HttpFoundation\\Response;\nuse Symfony\\Component\\Routing\\Annotation\\Route;\n\nclass ${1:Item}Controller extends AbstractController\n{\n    #[Route('/${2:items}', name: '${2:items}_index')]\n    public function index(): Response\n    {\n        return $this->json([]);\n    }\n}\n"),
            snippet("php", "entity", "Doctrine entity",
                    "<?php\n\nnamespace App\\Entity;\n\nuse Doctrine\\ORM\\Mapping as ORM;\n\n#[ORM\\Entity]\nclass ${1:Item}\n{\n    #[ORM\\Id, ORM\\GeneratedValue, ORM\\Column(type: 'integer')]\n    private ?int $id = null;\n\n    #[ORM\\Column(type: 'string', length: 200)]\n    private string $${2:name} = '';\n}\n"),
            snippet("php", "repository", "Doctrine repository",
                    "<?php\n\nnamespace App\\Repository;\n\nuse App\\Entity\\${1:Item};\nuse Doctrine\\Bundle\\DoctrineBundle\\Repository\\ServiceEntityRepository;\nuse Doctrine\\Persistence\\ManagerRegistry;\n\nclass ${1:Item}Repository extends ServiceEntityRepository\n{\n    public function __construct(ManagerRegistry $registry)\n    {\n        parent::__construct($registry, ${1:Item}::class);\n    }\n}\n"),
        },
        {detect("composer.json", {"symfony/framework-bundle", "symfony/console"}), detect("bin/console")}));

    out.push_back(manifest(
        "hela.phoenix", "Phoenix (Elixir)", "Backend",
        "Phoenix routers, controllers, schemas, changesets and LiveView snippets.", 20,
        {},
        {
            snippet("elixir", "router", "Phoenix router",
                    "defmodule ${1:MyAppWeb.Router} do\n  use ${1:MyAppWeb}, :router\n\n  scope \"/\", ${1:MyAppWeb} do\n    get \"/\", PageController, :home\n    resources \"/${2:items}\", ${3:Item}Controller\n  end\nend\n"),
            snippet("elixir", "controller", "Phoenix controller",
                    "defmodule ${1:MyAppWeb.ItemController} do\n  use ${1:MyAppWeb}, :controller\n\n  def index(conn, _params) do\n    items = ${2:MyApp}.list_items()\n    render(conn, :index, items: items)\n  end\nend\n"),
            snippet("elixir", "schema", "Ecto schema",
                    "defmodule ${1:MyApp.Item} do\n  use Ecto.Schema\n  import Ecto.Changeset\n\n  schema \"${2:items}\" do\n    field :${3:name}, :string\n    timestamps()\n  end\n\n  def changeset(item, attrs) do\n    item\n    |> cast(attrs, [:${3:name}])\n    |> validate_required([:${3:name}])\n  end\nend\n"),
            snippet("elixir", "liveview", "Phoenix LiveView",
                    "defmodule ${1:MyAppWeb.ItemLive} do\n  use ${1:MyAppWeb}, :live_view\n\n  @impl true\n  def mount(_params, _session, socket) do\n    {:ok, assign(socket, ${2:items}: [])}\n  end\n\n  @impl true\n  def render(assigns) do\n    ~H\"\"\"\n    <div>${3:Items}</div>\n    \"\"\"\n  end\nend\n"),
        },
        {detect("mix.exs", {"phoenix"})}));
    out.push_back(manifest(
        "hela.kubernetes", "Kubernetes & Helm", "DevOps",
        "Kubernetes manifests, Helm charts, kubectl/helm detection and deployment snippets.", 20,
        {},
        {
            snippet("yaml", "deployment", "Deployment",
                    "apiVersion: apps/v1\nkind: Deployment\nmetadata:\n  name: ${1:app}\nspec:\n  replicas: ${2:2}\n  selector:\n    matchLabels:\n      app: ${1:app}\n  template:\n    metadata:\n      labels:\n        app: ${1:app}\n    spec:\n      containers:\n        - name: ${1:app}\n          image: ${3:nginx:alpine}\n          ports:\n            - containerPort: ${4:80}\n"),
            snippet("yaml", "service", "Service",
                    "apiVersion: v1\nkind: Service\nmetadata:\n  name: ${1:app}\nspec:\n  selector:\n    app: ${1:app}\n  ports:\n    - port: ${2:80}\n      targetPort: ${3:80}\n"),
            snippet("yaml", "ingress", "Ingress",
                    "apiVersion: networking.k8s.io/v1\nkind: Ingress\nmetadata:\n  name: ${1:app}\nspec:\n  rules:\n    - host: ${2:example.com}\n      http:\n        paths:\n          - path: /\n            pathType: Prefix\n            backend:\n              service:\n                name: ${1:app}\n                port:\n                  number: ${3:80}\n"),
            snippet("yaml", "configmap", "ConfigMap",
                    "apiVersion: v1\nkind: ConfigMap\nmetadata:\n  name: ${1:app}-config\ndata:\n  ${2:LOG_LEVEL}: \"${3:info}\"\n"),
            snippet("yaml", "helmchart", "Helm Chart.yaml",
                    "apiVersion: v2\nname: ${1:chart}\ndescription: ${2:A Helm chart}\ntype: application\nversion: ${3:0.1.0}\nappVersion: \"${4:1.0.0}\"\n"),
        },
        {detect("Chart.yaml"), detect("kustomization.yaml"), detect("*.yaml", {"apiversion:"}),
         detect("*.yml", {"apiversion:"})}));

    out.push_back(manifest(
        "hela.ansible", "Ansible", "DevOps",
        "Ansible playbooks, tasks, handlers and roles; detects Ansible files and projects.", 20,
        {},
        {
            snippet("yaml", "playbook", "Ansible playbook",
                    "---\n- name: ${1:Configure hosts}\n  hosts: ${2:all}\n  become: true\n  tasks:\n    - name: ${3:Ensure package}\n      ansible.builtin.package:\n        name: ${4:git}\n        state: present\n"),
            snippet("yaml", "task", "Ansible task",
                    "- name: ${1:Task name}\n  ${2:ansible.builtin.command}: ${3:echo hello}\n  register: ${4:result}\n  changed_when: false\n"),
            snippet("yaml", "handler", "Ansible handler",
                    "  handlers:\n    - name: ${1:Restart service}\n      ansible.builtin.service:\n        name: ${2:app}\n        state: restarted\n"),
        },
        {detect("ansible.cfg"), detect("site.yml"), detect("playbook.yml"), detect("playbooks")}));

    out.push_back(manifest(
        "hela.githubactions", "GitHub Actions", "DevOps",
        "GitHub Actions workflows, jobs, steps and matrices; detects .github/workflows.", 20,
        {},
        {
            snippet("yaml", "workflow", "GitHub Actions workflow",
                    "name: ${1:CI}\n\non:\n  push:\n    branches: [${2:main}]\n  pull_request:\n\njobs:\n  ${3:build}:\n    runs-on: ubuntu-latest\n    steps:\n      - uses: actions/checkout@v4\n      - name: ${4:Run checks}\n        run: ${5:echo ok}\n"),
            snippet("yaml", "job", "workflow job",
                    "  ${1:test}:\n    runs-on: ${2:ubuntu-latest}\n    services:\n      db:\n        image: ${3:postgres:16}\n    steps:\n      - uses: actions/checkout@v4\n      - run: ${4:npm ci && npm test}\n"),
            snippet("yaml", "matrix", "matrix strategy",
                    "strategy:\n  matrix:\n    node: [${1:20, 22}]\nsteps:\n  - uses: actions/setup-node@v4\n    with:\n      node-version: ${{ matrix.node }}\n"),
        },
        {detect(".github/workflows")}));
    out.push_back(manifest(
        "hela.foundry", "Foundry (Solidity)", "Backend",
        "Foundry tests, deployment scripts and forge tooling; detects foundry.toml.", 20,
        {},
        {
            snippet("solidity", "test", "Forge test",
                    "contract ${1:Item}Test is Test {\n    ${2:Item} internal item;\n\n    function setUp() public {\n        item = new ${2:Item}();\n    }\n\n    function test_${3:InitialState}() public {\n        assertEq(${4:item.value()}, 0);\n    }\n}\n"),
            snippet("solidity", "script", "Forge deployment script",
                    "contract Deploy${1:Item} is Script {\n    function run() external {\n        vm.startBroadcast();\n        new ${1:Item}();\n        vm.stopBroadcast();\n    }\n}\n"),
        },
        {detect("foundry.toml")}));

    out.push_back(manifest(
        "hela.hardhat", "Hardhat", "Backend",
        "Hardhat configuration, deployment and test snippets; detects hardhat.config.*.", 20,
        {},
        {
            snippet("typescript", "config", "Hardhat config",
                    "import { HardhatUserConfig } from 'hardhat/config';\nimport '@nomicfoundation/hardhat-toolbox';\n\nconst config: HardhatUserConfig = {\n    solidity: '${1:0.8.24}',\n    networks: {\n        hardhat: {},\n    },\n};\n\nexport default config;\n"),
            snippet("typescript", "deploy", "Hardhat deploy script",
                    "import { ethers } from 'hardhat';\n\nasync function main() {\n    const factory = await ethers.getContractFactory('${1:Item}');\n    const contract = await factory.deploy();\n    await contract.waitForDeployment();\n    console.log('Deployed to', await contract.getAddress());\n}\n\nmain().catch(console.error);\n"),
        },
        {detect("hardhat.config.*")}));

    out.push_back(manifest(
        "hela.qt", "Qt / QML", "Desktop",
        "Qt classes, signals/slots, CMake setup and QML snippets; detects qmake .pro and Qt CMake projects.", 20,
        {language("qml", "QML", {".qml", ".qmlproject"}, {}, "qml", {}, {})},
        {
            snippet("cpp", "qobject", "Qt QObject class",
                    "class ${1:Widget} : public QObject {\n    Q_OBJECT\npublic:\n    explicit ${1:Widget}(QObject* parent = nullptr);\n\nsignals:\n    void ${2:changed}();\n\npublic slots:\n    void ${3:update}();\n};\n"),
            snippet("cpp", "connect", "Qt signal/slot connect",
                    "connect(${1:sender}, &${2:Sender}::${3:signal}, this, &${4:Receiver}::${5:slot});\n"),
            snippet("qml", "component", "QML component",
                    "import QtQuick\nimport QtQuick.Controls\n\nApplicationWindow {\n    width: ${1:960}\n    height: ${2:640}\n    visible: true\n    title: \"${3:Title}\"\n\n    ${4}\n}\n"),
        },
        {detect("*.pro"), detect("CMakeLists.txt", {"find_package(qt"}), detect("*.qml")}));

    out.push_back(manifest(
        "hela.unreal", "Unreal Engine", "Game",
        "Unreal C++ macro, gameplay class and module snippets; detects .uproject files.", 20,
        {},
        {
            snippet("cpp", "uclass", "Unreal UCLASS",
                    "UCLASS()\nclass ${1:MYGAME_API} A${2:MyActor} : public AActor\n{\n    GENERATED_BODY()\n\npublic:\n    ${3}\n};\n"),
            snippet("cpp", "uproperty", "Unreal UPROPERTY",
                    "UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = \"${1:Stats}\")\nfloat ${2:Speed} = ${3:100.0f};\n"),
            snippet("cpp", "ufunction", "Unreal UFUNCTION",
                    "UFUNCTION(BlueprintCallable, Category = \"${1:Actions}\")\nvoid ${2:DoAction}();\n"),
            snippet("cpp", "gamemode", "Unreal GameMode",
                    "UCLASS()\nclass A${1:MyGameMode} : public AGameModeBase\n{\n    GENERATED_BODY()\n\npublic:\n    A${1:MyGameMode}();\n};\n"),
        },
        {detect("*.uproject")}));

    out.push_back(manifest(
        "hela.postgres", "PostgreSQL", "Data",
        "PostgreSQL schema, indexing, upsert and trigger snippets; detects Docker/Compose PostgreSQL projects.", 20,
        {},
        {
            snippet("sql", "table", "PostgreSQL table",
                    "CREATE TABLE IF NOT EXISTS ${1:items} (\n    id BIGSERIAL PRIMARY KEY,\n    ${2:name} TEXT NOT NULL,\n    created_at TIMESTAMPTZ NOT NULL DEFAULT now()\n);\n"),
            snippet("sql", "upsert", "PostgreSQL upsert",
                    "INSERT INTO ${1:items} (id, ${2:name})\nVALUES (\\$1, \\$2)\nON CONFLICT (id) DO UPDATE SET ${2:name} = EXCLUDED.${2:name};\n"),
            snippet("sql", "index", "expression index",
                    "CREATE INDEX IF NOT EXISTS ${1:items}_${2:name}_idx\n    ON ${1:items} USING btree (lower(${2:name}));\n"),
        },
        {detect("docker-compose.yml", {"postgres"}), detect("docker-compose.yaml", {"postgres"}),
         detect("*.sql", {"bigserial", "timestamptz"})}));

    return out;
}

} // namespace hela::ext::builtin
