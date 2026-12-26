#pragma once

// DSH/Cordis 风格 JS Facade 引导脚本。每个插件拥有独立 QJSEngine，在主脚本执行前注入。
// 注意：Qt 6.4 QV4 无 globalThis，通过非严格 IIFE 的 this 获取全局对象；不使用 .bind(QObjectMethod)。
namespace itsl3 {

inline const char* pluginBootstrapJs() {
    return R"ITSL3JS(
(function (g) {
    function toStringList(v) {
        var out = [];
        if (!v) return out;
        var n = Number(v.length || 0);
        for (var i = 0; i < n && i < 64; ++i) {
            var s = String(v[i]);
            if (s) out.push(s);
        }
        return out;
    }

    function makeServiceProxy(bridge, name) {
        return new Proxy({}, {
            get: function (t, prop) {
                if (typeof prop !== "string" || prop === "then") return undefined;
                if (prop === "available") return bridge.hasService(name);
                if (prop === "serviceName") return name;
                return function () {
                    var args = Array.prototype.slice.call(arguments);
                    return bridge.callService(name, prop, args);
                };
            }
        });
    }

    function wrapConfig(rawConfig) {
        return new Proxy({}, {
            get: function (t, prop) {
                if (typeof prop !== "string") return undefined;
                if (prop === "get") return function (k, d) { return rawConfig.get(k, d); };
                if (prop === "set") return function (k, v) { return rawConfig.set(k, v); };
                if (prop === "onChange") return function (cb) { return rawConfig.onChange(cb); };
                if (prop === "values") return rawConfig.values;
                return rawConfig.get(prop);
            },
            set: function (t, prop, value) {
                if (typeof prop === "string") return rawConfig.set(prop, value);
                return false;
            },
            ownKeys: function () {
                var vals = rawConfig.values || {};
                return Object.keys(vals);
            },
            getOwnPropertyDescriptor: function () {
                return { enumerable: true, configurable: true };
            }
        });
    }

    g.__itsl3SetupGlobals = function (raw) {
        var bridge = raw.cordis;
        g.setTimeout = function (fn, ms) {
            var extra = Array.prototype.slice.call(arguments, 2);
            return bridge.setTimer(Number(ms) || 0, false, function () { return fn.apply(null, extra); });
        };
        g.setInterval = function (fn, ms) {
            var extra = Array.prototype.slice.call(arguments, 2);
            return bridge.setTimer(Number(ms) || 0, true, function () { return fn.apply(null, extra); });
        };
        var clearFn = function (id) { bridge.clearTimer(Number(id) || 0); };
        g.clearTimeout = clearFn;
        g.clearInterval = clearFn;
        g.module = { exports: {} };
        g.exports = g.module.exports;
        g.console = {
            log: function () { bridge.log("info", Array.prototype.slice.call(arguments).join(" ")); },
            info: function () { bridge.log("info", Array.prototype.slice.call(arguments).join(" ")); },
            warn: function () { bridge.log("warn", Array.prototype.slice.call(arguments).join(" ")); },
            error: function () { bridge.log("error", Array.prototype.slice.call(arguments).join(" ")); }
        };
    };

    g.__itsl3BuildFacade = function (raw) {
        var bridge = raw.cordis;
        var facadeRef = null;

        function makeDisposer(handle) {
            var d = function () { bridge.offEvent(handle); };
            d.handle = handle;
            d.dispose = d;
            return d;
        }

        function callListeners(name, args) {
            var hs = bridge.handles(name);
            var results = [];
            for (var i = 0; i < hs.length; ++i) {
                results.push(bridge.callHandle(hs[i], args));
            }
            return results;
        }

        var target = {
            pluginId: raw.pluginId,
            pluginInfo: raw.pluginInfo,
            instances: raw.instances,
            storage: raw.storage,
            shell: raw.shell,
            dev: raw.dev,
            hasPermission: function (p) { return raw.hasPermission(String(p)); },
            launch: raw.launch,
            services: raw.services,
            ui: raw.ui,
            net: raw.net,
            processes: raw.processes,
            fs: raw.fs,
            ai: raw.ai,
            secrets: raw.secrets,
            crash: raw.crash,
            server: raw.server,
            clipboard: raw.clipboard,
            commands: {
                register: function (id, handler, options) {
                    var h = raw.commands.registerCommand(String(id), handler, options || {});
                    var active = !!h;
                    var disposer = function () {
                        if (!active) return;
                        active = false;
                        raw.commands.removeCommand(h);
                    };
                    disposer.handle = h;
                    return disposer;
                },
                execute: function (id, args) { return raw.commands.executeCommand(String(id), args || []); },
                list: function () { return raw.commands.listCommands(); }
            },
            config: wrapConfig(raw.config),
            logger: {
                debug: function (m) { bridge.log("debug", String(m)); },
                info: function (m) { bridge.log("info", String(m)); },
                warn: function (m) { bridge.log("warn", String(m)); },
                error: function (m) { bridge.log("error", String(m)); }
            },
            effect: function (setup) { return raw.effect(setup); },
            onDispose: function (fn) { return raw.onDispose(fn); },
            dispose: function () { raw.dispose(); },

            get: function (name, strict) {
                var key = String(name);
                if (!bridge.hasService(key)) {
                    if (strict) throw new Error("插件服务未就绪：" + key);
                    return undefined;
                }
                return makeServiceProxy(bridge, key);
            },
            provide: function (name, value) {
                var handlers = value;
                if (typeof value === "function") handlers = { call: value, apply: value };
                if (!handlers || typeof handlers !== "object")
                    throw new Error("ctx.provide(name, value) 需要对象或函数");
                return bridge.provideService(String(name), handlers);
            },
            hasService: function (name) { return bridge.hasService(String(name)); },
            listServices: function () { return bridge.serviceNames(); },

            inject: function (deps, callback) {
                if (typeof callback !== "function") throw new Error("ctx.inject(deps, callback) 需要回调函数");
                var names = toStringList(deps);
                var activeGroup = 0;
                var disposed = false;

                function ready() {
                    for (var i = 0; i < names.length; ++i) {
                        if (!bridge.hasService(names[i])) return false;
                    }
                    return true;
                }
                function stop() {
                    if (activeGroup) {
                        var gid = activeGroup;
                        activeGroup = 0;
                        bridge.disposeGroup(gid);
                    }
                }
                function start() {
                    if (disposed || activeGroup || !ready()) return;
                    var gid = bridge.beginGroup();
                    if (!gid) return;
                    activeGroup = gid;
                    try {
                        var ret = callback(facadeRef);
                        if (typeof ret === "function") bridge.addDisposer(ret);
                        bridge.endGroup(gid);
                    } catch (err) {
                        activeGroup = 0;
                        bridge.rollbackGroup();
                        bridge.log("error", "inject 回调异常：" + String(err));
                    }
                }
                var onSvc = function () {
                    if (!ready()) stop();
                    else start();
                };
                if (names.length) {
                    bridge.servicesChanged.connect(onSvc);
                    raw.onDispose(function () {
                        disposed = true;
                        try { bridge.servicesChanged.disconnect(onSvc); } catch (e) {}
                        stop();
                    });
                    start();
                } else {
                    start();
                }
                return function () {
                    if (disposed) return;
                    disposed = true;
                    try { bridge.servicesChanged.disconnect(onSvc); } catch (e) {}
                    stop();
                };
            },

            on: function (name, fn, opts) {
                opts = opts || {};
                var h = bridge.onEvent(String(name), fn, opts.once === true, opts.prepend === true);
                return h ? makeDisposer(h) : function () {};
            },
            once: function (name, fn) {
                var h = bridge.onEvent(String(name), fn, true, false);
                return h ? makeDisposer(h) : function () {};
            },
            off: function (targetOrHandle) {
                if (typeof targetOrHandle === "string") bridge.offEvent(targetOrHandle);
                else if (typeof targetOrHandle === "function") {
                    if (targetOrHandle.handle) bridge.offEvent(targetOrHandle.handle);
                    else targetOrHandle();
                }
            },
            emit: function (name) {
                var args = Array.prototype.slice.call(arguments, 1);
                callListeners(String(name), args);
            },
            parallel: function (name) {
                var args = Array.prototype.slice.call(arguments, 1);
                var hs = bridge.handles(String(name));
                var tasks = [];
                for (var i = 0; i < hs.length; ++i) {
                    tasks.push(Promise.resolve(bridge.callHandle(hs[i], args)));
                }
                return Promise.all(tasks);
            },
            serial: function (name) {
                var args = Array.prototype.slice.call(arguments, 1);
                var hs = bridge.handles(String(name));
                var seq = Promise.resolve([]);
                var results = [];
                hs.forEach(function (h) {
                    seq = seq.then(function () {
                        return Promise.resolve(bridge.callHandle(h, args)).then(function (r) {
                            results.push(r);
                        });
                    });
                });
                return seq.then(function () { return results; });
            },
            bail: function (name) {
                var args = Array.prototype.slice.call(arguments, 1);
                var hs = bridge.handles(String(name));
                for (var i = 0; i < hs.length; ++i) {
                    var r = bridge.callHandle(hs[i], args);
                    if (r !== undefined && r !== null && r !== false) return r;
                }
                return undefined;
            },
            waterfall: function (name, value) {
                var hs = bridge.handles(String(name));
                function step(i, current) {
                    if (i >= hs.length) return current;
                    var advanced = false;
                    function next(nextVal) {
                        if (advanced) return current;
                        advanced = true;
                        return step(i + 1, arguments.length ? nextVal : current);
                    }
                    var out = bridge.callHandle(hs[i], [current, next]);
                    return out === undefined ? next() : out;
                }
                return Promise.resolve(step(0, value));
            }
        };

        target.events = {
            on: target.on,
            once: target.once,
            off: target.off,
            emit: target.emit,
            emitEvent: function (name, payload) { bridge.emitHostEvent(String(name), payload || {}); },
            emitEventMap: function (name, payload) { bridge.emitHostEvent(String(name), payload || {}); }
        };

        facadeRef = new Proxy(target, {
            get: function (t, prop) {
                if (typeof prop !== "string") return t[prop];
                if (prop in t) return t[prop];
                if (bridge.hasService(prop)) return makeServiceProxy(bridge, prop);
                return undefined;
            },
            has: function (t, prop) {
                if (prop in t) return true;
                return typeof prop === "string" && bridge.hasService(prop);
            }
        });
        return facadeRef;
    };

    g.__itsl3ResolveEntry = function () {
        var exp = g.module ? g.module.exports : null;
        var fn = null, deps = [];
        if (typeof exp === "function") {
            fn = exp;
            deps = exp.inject || [];
        } else if (exp && typeof exp.apply === "function") {
            fn = exp.apply;
            deps = exp.inject || [];
        }
        if (!fn && typeof g.apply === "function") {
            fn = g.apply;
            if (typeof g.inject !== "undefined") deps = g.inject;
        }
        if (!fn && g.plugin && typeof g.plugin.apply === "function") {
            fn = g.plugin.apply;
            deps = g.plugin.inject || deps;
        }
        return { fn: fn || null, inject: deps || [] };
    };

    g.__itsl3InvokeApply = function (raw, applyFn, depsArr, defaultInjectArr) {
        var facade = g.__itsl3BuildFacade(raw);
        var bridge = raw.cordis;
        var deps = toStringList(depsArr && depsArr.length ? depsArr : defaultInjectArr);

        function run() {
            var ret = applyFn.call(facade, facade);
            if (typeof ret === "function") {
                bridge.addDisposer(ret);
            } else if (ret && typeof ret.then === "function") {
                ret.then(function (cleanup) {
                    if (typeof cleanup === "function" && !raw.disposed) bridge.addDisposer(cleanup);
                }, function (err) {
                    bridge.log("error", "异步 apply 异常：" + String(err));
                });
            }
        }

        try {
            if (deps.length) facade.inject(deps, function () { run(); });
            else run();
            return { ok: true, error: "" };
        } catch (err) {
            var msg = String(err && err.message ? err.message : err);
            if (err && err.lineNumber) msg += "（第 " + err.lineNumber + " 行）";
            return { ok: false, error: msg };
        }
    };
})(function () { return this; }());
)ITSL3JS";
}

} // namespace itsl3
